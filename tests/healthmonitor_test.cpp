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

    void accountSessionIsBoundToOneServer()
    {
        HealthServer first;
        HealthServer second;
        QVERIFY(first.listen(QHostAddress::LocalHost));
        QVERIFY(second.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(first.url());
        ApiClient api(&config);
        const QJsonObject session{{"login", "tester"}, {"expires_at", QDateTime::currentDateTimeUtc().addSecs(3600).toString(Qt::ISODate)}, {"token", "session-test"}, {"name", "Анна"}, {"role", "employee"}};
        QVERIFY(api.setSession(session));

        auto *signedRequest = api.get("log");
        QCOMPARE(signedRequest->request().rawHeader("Authorization"), QByteArray("Bearer session-test"));
        QTRY_VERIFY(signedRequest->isFinished());
        signedRequest->deleteLater();

        config.setBaseUrl(second.url());
        config.save();
        QVERIFY(!api.signedIn());
        auto *anonymous = api.get("log");
        QVERIFY(!anonymous->request().hasRawHeader("Authorization"));
        QTRY_VERIFY(anonymous->isFinished());
        anonymous->deleteLater();

        second.status = "401 Unauthorized";
        QVERIFY(api.setSession(session));
        auto *expired = api.get("log");
        QTRY_VERIFY(expired->isFinished() && !api.signedIn());
        expired->deleteLater();

        config.setBaseUrl("http://warehouse.example");
        config.save();
        QVERIFY(!api.canSendCredentials());
        QVERIFY(!api.setSession(session));
        config.setBaseUrl("https://warehouse.example");
        config.save();
        QVERIFY(!api.signedIn());
        QVERIFY(api.canSendCredentials());

        for (const auto *address : {"ftp://warehouse.example", "http://user@warehouse.example",
                                    "http://warehouse.example?query", "https://warehouse.example#fragment",
                                    "http:///missing-host"}) {
            config.setBaseUrl(address);
            config.save();
            QVERIFY(!api.canSendCredentials());
            QVERIFY(!api.setSession(session));
        }
    }

    void privateHttpAddressPolicy()
    {
        AppConfig config;
        for (const auto *url : {"http://10.1.2.3", "http://172.16.0.1:8000",
                                "http://172.31.255.254/api", "http://192.168.31.77:8000/"}) {
            config.setBaseUrl(url);
            ApiClient api(&config);
            QVERIFY(api.usesRemoteHttp());
#ifdef SMARTWH_ALLOW_LAN_HTTP
            QVERIFY2(api.canSendCredentials(), url);
#else
            QVERIFY2(!api.canSendCredentials(), url);
#endif
        }
        for (const auto *url : {"http://172.15.255.255", "http://172.32.0.1", "http://192.169.1.1",
                                "http://8.8.8.8", "http://192.168.0.1.example.org", "http://10.1",
                                "http://192.168.0.01", "http://user@192.168.0.1", "http://10.1.2.3?x",
                                "http://10.1.2.3#x", "http://[::ffff:192.168.1.2]"}) {
            config.setBaseUrl(url);
            ApiClient api(&config);
            QVERIFY2(!api.canSendCredentials(), url);
        }
    }

    void sessionExpiresWithoutAnotherApiCall()
    {
        AppConfig config;
        config.setBaseUrl("https://warehouse.example");
        ApiClient api(&config);
        QSignalSpy expired(&api, &ApiClient::sessionExpired);
        QJsonObject session{{"token", "test"}, {"login", "employee"}, {"name", "Сотрудник"},
                            {"role", "employee"}, {"expires_at", "2020-01-01T00:00:00Z"}};
        QVERIFY(!api.setSession(session));
        session["expires_at"] = QDateTime::currentDateTimeUtc().addMSecs(800).toString(Qt::ISODateWithMs);
        QVERIFY(api.setSession(session));
        QCOMPARE(api.accountLogin(), QStringLiteral("employee"));
        QTRY_COMPARE(expired.count(), 1);
        QVERIFY(!api.signedIn());
        QVERIFY(api.accountLogin().isEmpty());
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
