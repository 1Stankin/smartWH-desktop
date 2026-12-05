#include "apiclient.h"
#include "appconfig.h"

#include <QNetworkReply>
#include <QSignalSpy>
#include <QSettings>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

namespace {

class HealthServer : public QTcpServer
{
public:
    HealthServer()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            auto *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
                    return;
                const QByteArray path = socket->readAll().split(' ').value(1);
                ++requests[path];
                if (holdHealth && path == "/health")
                    return;
                socket->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\n"
                              "Connection: close\r\nContent-Length: " + QByteArray::number(body.size())
                              + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
    }

    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }

    QByteArray status = "200 OK";
    QByteArray body = R"({"ok":true,"service":"wms"})";
    bool holdHealth = false;
    QHash<QByteArray, int> requests;
};

}

class HealthMonitorTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QCoreApplication::setOrganizationName("healthmonitor_test");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
    }

    void rejectsErrorsAndRecovers()
    {
        HealthServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        ApiClient api(&config);
        QList<ConnectionStatus> states;
        connect(&api, &ApiClient::connectionStateChanged, this, [&](ConnectionStatus s) { states << s; });

        api.startHealthMonitoring(75);
        QCOMPARE(states.size(), 1);
        QVERIFY(states.last() == ConnectionStatus::Checking);
        QTRY_VERIFY(states.last() == ConnectionStatus::Online);
        server.status = "502 Bad Gateway";
        QTRY_VERIFY(states.last() == ConnectionStatus::Offline);
        server.status = "200 OK";
        server.body = R"({"ok":true,"service":"another"})";
        const int probes = server.requests.value("/health");
        QTRY_VERIFY(server.requests.value("/health") >= probes + 2);
        QCOMPARE(states.size(), 3);
        QCOMPARE(server.requests.size(), 1);

        // A successful ordinary request cannot mark an unrelated service healthy.
        auto *reply = api.get(QStringLiteral("state"));
        QSignalSpy finished(reply, &QNetworkReply::finished);
        QTRY_COMPARE(finished.count(), 1);
        QVERIFY(ApiClient::isSuccess(reply));
        reply->deleteLater();
        QVERIFY(states.last() == ConnectionStatus::Offline);

        server.body = R"({"ok":true,"service":"wms"})";
        QTRY_VERIFY(states.last() == ConnectionStatus::Online);
        QCOMPARE(states.size(), 4);
    }

    void deadlineAndAddressChange()
    {
        HealthServer first;
        HealthServer second;
        QVERIFY(first.listen(QHostAddress::LocalHost));
        QVERIFY(second.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(first.url());
        ApiClient api(&config);
        auto state = ConnectionStatus::Checking;
        connect(&api, &ApiClient::connectionStateChanged, this, [&](ConnectionStatus s) { state = s; });

        first.holdHealth = true;
        api.startHealthMonitoring(100);
        QTRY_COMPARE(first.requests.value("/health"), 1);
        QTest::qWait(250);
        QCOMPARE(first.requests.value("/health"), 1);
        QTRY_VERIFY(state == ConnectionStatus::Offline);
        QTRY_COMPARE(first.requests.value("/health"), 2);
        config.setBaseUrl(second.url());
        config.save();
        QVERIFY(state == ConnectionStatus::Checking);
        QTRY_VERIFY(state == ConnectionStatus::Online);
        QTRY_VERIFY(second.requests.value("/health") >= 2);
        QCOMPARE(first.requests.value("/health"), 2);
        QVERIFY(state == ConnectionStatus::Online);
    }

private:
    QTemporaryDir m_settings;
};

QTEST_GUILESS_MAIN(HealthMonitorTest)
#include "healthmonitor_test.moc"
