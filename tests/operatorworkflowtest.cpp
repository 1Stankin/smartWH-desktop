#include "jsoncodec.h"
#include "accountdialog.h"
#include "apiclient.h"
#include "appconfig.h"
#include "dialogs.h"
#include "homepage.h"
#include "maincontroller.h"
#include "mainwindow.h"
#include "mappage.h"
#include "models.h"
#include "services.h"
#include "productspage.h"
#include "taskspage.h"
#include "theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QHostAddress>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QLayout>
#include <QLabel>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QDir>
#include <QListView>
#include <QListWidget>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTableView>
#include <QTableWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrlQuery>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <QtTest>

namespace {

class WarehouseServer : public QTcpServer
{
public:
    WarehouseServer()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            auto *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                const QByteArray request = socket->peek(socket->bytesAvailable());
                const int headerEnd = request.indexOf("\r\n\r\n");
                if (headerEnd < 0)
                    return;
                int contentLength = 0;
                for (const auto &line : request.left(headerEnd).split('\n')) {
                    if (line.toLower().startsWith("content-length:"))
                        contentLength = line.mid(sizeof("content-length:") - 1).trimmed().toInt();
                }
                if (request.size() - headerEnd - 4 < contentLength)
                    return;
                socket->readAll();
                const QUrl url = QUrl::fromEncoded(request.split(' ').value(1));
                ++requests[url.path()];
                lastHeaders[url.path()] = request.left(headerEnd).toLower();
                if (useTags && request.toLower().contains("if-none-match:") &&
                    (url.path() == "/state" || url.path() == "/tasks")) {
                    socket->write("HTTP/1.1 304 Not Modified\r\nConnection: close\r\n\r\n");
                    socket->disconnectFromHost();
                    return;
                }
                if (url.path() == QStringLiteral("/health")) {
                    reply(socket, QJsonObject{{"ok", true}, {"service", "wms"}});
                } else if (url.path() == QStringLiteral("/auth/login") && request.startsWith("POST ")) {
                    loginBody = QJsonDocument::fromJson(request.mid(headerEnd + 4)).object();
                    reply(socket, QJsonObject{{"login", "tester"}, {"expires_at", QDateTime::currentDateTimeUtc().addSecs(3600).toString(Qt::ISODate)}, {"token", "test-session"}, {"name", "Анна"}, {"role", "employee"}});
                } else if (url.path() == QStringLiteral("/employees/invitations")) {
                    reply(socket, invitation, "201 Created");
                } else if (url.path() == QStringLiteral("/employees")) {
                    if (holdEmployees) {
                        pendingEmployees = socket;
                    } else {
                        replyEmployees(socket);
                    }
                } else if (request.startsWith("POST /dataset/import ")) {
                    uploadedDataset = QJsonDocument::fromJson(request.mid(headerEnd + 4)).object();
                    if (rejectImport) {
                        reply(socket, QJsonObject{{"code", "invalid_dataset"},
                                                  {"detail", "Неизвестный SKU в остатках"}},
                              "422 Unprocessable Entity");
                        return;
                    }
                    quantity = 12;
                    taskVisible = false;
                    reply(socket, QJsonObject{{"ok", true}, {"cells", 1}, {"products", 1},
                                              {"stock_rows", 1}, {"units", 12}, {"reset_token", "new"}});
                } else if (request.startsWith("GET /dataset/export ")) {
                    if (holdExport)
                        pendingExport = socket;
                    else if (rejectExport)
                        reply(socket, QJsonObject{{"detail", "Ошибка выгрузки"}}, "503 Service Unavailable");
                    else
                        reply(socket, exportedDataset());
                } else if (url.path() == QStringLiteral("/state")) {
                    if (holdState) {
                        pendingState = socket;
                        return;
                    }
                    replyState(socket);
                } else if (url.path() == QStringLiteral("/products")) {
                    if (rejectCatalog) {
                        reply(socket, {}, "503 Service Unavailable");
                        return;
                    }
                    const int offset = QUrlQuery(url).queryItemValue(QStringLiteral("offset")).toInt();
                    offsets.append(offset);
                    QJsonArray rows;
                    for (int i = offset; i < qMin(productCount, offset + 500); ++i) {
                        rows.append(QJsonObject{{"sku", QStringLiteral("SKU-%1").arg(i)},
                                                {"name", QStringLiteral("Товар %1").arg(i)},
                                                {"source_name", QStringLiteral("Этикетка %1").arg(i)},
                                                {"category", i == 500 ? "Редкая категория" : "Основная"},
                                                {"unit", "шт."}, {"total", 99}});
                    }
                    reply(socket, QJsonObject{{"reset_token", warehouseToken}, {"count", productCount}, {"products", rows}});
                } else if (request.startsWith("POST /tasks ")) {
                    socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Type: text/html\r\n\r\n<html>login</html>");
                    socket->disconnectFromHost();
                } else if (url.path() == QStringLiteral("/tasks/1/cancel")) {
                    if (rejectStale)
                        reply(socket, QJsonObject{{"code", "stale_task"}}, "409 Conflict");
                    else
                        reply(socket, QJsonObject{{"ok", true}});
                } else if (url.path() == QStringLiteral("/tasks")) {
                    QJsonArray tasks;
                    if (taskVisible)
                        tasks.append(QJsonObject{{"id", 1}, {"task_uid", taskUid}, {"status", taskStatus}, {"sku", taskSku}, {"qty", 1}});
                    reply(socket, QJsonObject{{"reset_token", warehouseToken}, {"tasks", tasks}});
                } else if (request.startsWith("DELETE /tasks/1 ")) {
                    taskVisible = false;
                    QJsonObject result{{"ok", true}, {"deleted", 1}, {"already", alreadyDeleted}};
                    if (!alreadyDeleted)
                        result.insert("status", taskStatus);
                    reply(socket, result);
                } else if (url.path() == QStringLiteral("/tasks/1/confirm")) {
                    --quantity;
                    reply(socket, QJsonObject{{"ok", true}, {"task", 1}, {"moved", 1}});
                } else if (url.path() == QStringLiteral("/placement/suggest")) {
                    if (QUrlQuery(url).queryItemValue(QStringLiteral("qty")) == QStringLiteral("1")) {
                        pendingSuggestion = socket;
                        return;
                    }
                    replySuggestion(socket, QStringLiteral("A-1-2"));
                } else {
                    reply(socket, QJsonObject{{"entries", QJsonArray{}}});
                }
            });
        });
    }

    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }
    QJsonObject loginBody;

    void replyState(QTcpSocket *socket) const
    {
        replyState(socket, quantity);
    }

    void replyState(QTcpSocket *socket, int stockQuantity) const
    {
        const QJsonObject stock{{"sku", "SKU-0"}, {"qty", stockQuantity}};
        QJsonArray rows{stock};
        if (secondQuantity > 0)
            rows.append(QJsonObject{{"sku", "SKU-1"}, {"qty", secondQuantity}, {"barcode", "2000000000022"}});
        const QJsonObject cell{{"address", "A-1-1"}, {"zone", "A"}, {"row", 1}, {"col", 1},
                               {"capacity", 50}, {"total", stockQuantity + secondQuantity}, {"rows", rows}};
        reply(socket, QJsonObject{{"reset_token", warehouseToken}, {"cells", QJsonArray{cell}}});
    }

    void replySuggestion(QTcpSocket *socket, const QString &address) const
    {
        const QJsonObject cell{{"address", address}, {"free", 30}};
        reply(socket, QJsonObject{{"suggestions", QJsonArray{cell}}});
    }

    QJsonObject exportedDataset() const
    {
        const QJsonObject cell{{"address", "A-1-1"}, {"zone", "A"}, {"row", 1}, {"col", 1}, {"capacity", 50}};
        const QJsonObject product{{"sku", "SKU-0"}, {"name", "Товар"}, {"barcode", "2000000000015"}};
        const QJsonObject stock{{"address", "A-1-1"}, {"sku", "SKU-0"}, {"qty", quantity}, {"lot", "Партия 2"}};
        return {{"cells", QJsonArray{cell}}, {"products", QJsonArray{product}}, {"stock", QJsonArray{stock}}};
    }

    void completeExport() { reply(pendingExport, exportedDataset()); }

    void replyEmployees(QTcpSocket *socket) const
    {
        const QJsonObject employee{{"name", "Анна Смирнова"}, {"login", "smirnova"}};
        reply(socket, QJsonObject{{"employees", QJsonArray{employee}}});
    }

    QJsonObject invitation;
    bool holdEmployees = false;
    QPointer<QTcpSocket> pendingEmployees;
    QPointer<QTcpSocket> pendingExport;
    bool holdExport = false;
    bool rejectExport = false;
    bool rejectImport = false;
    QHash<QString, QByteArray> lastHeaders;
    bool useTags = false;
    bool rejectCatalog = false;
    bool rejectStale = false;
    int secondQuantity = 0;
    bool holdState = false;
    int quantity = 7;
    int productCount = 1;
    bool taskVisible = true;
    bool alreadyDeleted = false;
    QJsonObject uploadedDataset;
    QString taskStatus = QStringLiteral("new");
    QString warehouseToken = QStringLiteral("demo");
    QString taskUid = QString(32, QLatin1Char('a'));
    QString taskSku = QStringLiteral("OLD");
    QHash<QString, int> requests;
    QList<int> offsets;
    QPointer<QTcpSocket> pendingState;
    QPointer<QTcpSocket> pendingSuggestion;

private:
    void reply(QTcpSocket *socket, const QJsonObject &object, const QByteArray &status = "200 OK") const
    {
        const QByteArray body = QJsonDocument(object).toJson(QJsonDocument::Compact);
        socket->write("HTTP/1.1 " + status + (useTags ? "\r\nETag: W/\"test\"" : "") + "\r\nContent-Type: application/json\r\nConnection: close\r\n"
                      "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        socket->disconnectFromHost();
    }
};

SettingsDialog *openSettings(MainWindow &window)
{
    auto *button = window.findChild<QPushButton *>(QStringLiteral("settingsButton"));
    if (!button)
        return nullptr;
    button->click();
    return qobject_cast<SettingsDialog *>(QApplication::activeModalWidget());
}

} // namespace

class OperatorWorkflowTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        QCoreApplication::setOrganizationName(QStringLiteral("SmartWarehouseTest"));
        QCoreApplication::setApplicationName(QStringLiteral("OperatorWorkflow"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, m_settings.path());
        Theme::installStyle();
        Theme::installFonts();
        Theme::instance().apply();
    }

    void themeTransitionKeepsTheVisibleFrameOnReversal()
    {
        auto &theme = Theme::instance();
        const auto initialMode = theme.mode();
        theme.setReducedMotion(false);
        MainWindow window;
        auto *toggle = window.findChild<QPushButton *>(QStringLiteral("ThemeButton"));
        auto *overlay = window.findChild<QWidget *>(QStringLiteral("ThemeTransition"));
        QVERIFY(toggle && overlay);
        auto *fade = overlay->findChild<QVariantAnimation *>();
        QVERIFY(fade);
        window.show();
        QVERIFY(!overlay->isVisible());
        QVERIFY(overlay->testAttribute(Qt::WA_TransparentForMouseEvents));
        QCOMPARE(overlay->focusPolicy(), Qt::NoFocus);

        // A solid tile lets the test sample the real composite at any screen density.
        QWidget tile(&window);
        tile.setGeometry(10, 10, 20, 20);
        auto colorTile = [&] {
            tile.setStyleSheet(theme.isDark() ? QStringLiteral("background-color: black")
                                              : QStringLiteral("background-color: white"));
        };
        connect(&theme, &Theme::changed, &tile, colorTile);
        colorTile();
        tile.show();
        auto sample = [&] {
            const QPixmap frame = window.grab();
            const int pos = qRound(20 * frame.devicePixelRatio());
            return frame.toImage().pixelColor(pos, pos);
        };
        const QColor original = sample();
        QSignalSpy changes(&theme, &Theme::changed);
        toggle->click();
        QCOMPARE(changes.count(), 1);
        QVERIFY(overlay->isVisible());
        QCOMPARE(sample(), original);
        fade->setCurrentTime(fade->duration() / 2);
        const QColor halfway = sample();
        QVERIFY(halfway.red() > 0 && halfway.red() < 255);

        toggle->click();
        QCOMPARE(changes.count(), 2);
        QCOMPARE(theme.mode(), initialMode);
        QCOMPARE(sample(), halfway);
        QTRY_VERIFY(!overlay->isVisible());
        QCOMPARE(sample(), original);
        QCOMPARE(QSettings().value(QStringLiteral("ui/theme")).toString(),
                 initialMode == Theme::Mode::Dark ? QStringLiteral("dark") : QStringLiteral("light"));
    }

    void themeTransitionFinishesOnResizeOrReducedMotion()
    {
        auto &theme = Theme::instance();
        const auto initialMode = theme.mode();
        theme.setReducedMotion(false);
        MainWindow window;
        auto *toggle = window.findChild<QPushButton *>(QStringLiteral("ThemeButton"));
        auto *overlay = window.findChild<QWidget *>(QStringLiteral("ThemeTransition"));
        QVERIFY(toggle && overlay);
        window.show();
        toggle->click();
        QVERIFY(overlay->isVisible());
        window.resize(window.width() + 10, window.height());
        QVERIFY(!overlay->isVisible());

        toggle->click();
        QVERIFY(overlay->isVisible());
        theme.setReducedMotion(true);
        QVERIFY(!overlay->isVisible());
        toggle->click();
        QVERIFY(!overlay->isVisible());
        theme.setMode(initialMode);
        theme.setReducedMotion(false);
    }

    void dashboardMetricCardsOpenTheirSections_data()
    {
        QTest::addColumn<QString>("prefix");
        QTest::addColumn<int>("destination");
        QTest::newRow("products") << QStringLiteral("products") << 1;
        QTest::newRow("cells") << QStringLiteral("cells") << 2;
        QTest::newRow("tasks") << QStringLiteral("tasks") << 3;
        QTest::newRow("operations") << QStringLiteral("operations") << 4;
    }

    void dashboardMetricCardsOpenTheirSections()
    {
        QFETCH(QString, prefix);
        QFETCH(int, destination);
        AppConfig config;
        MainWindow window;
        MainController controller(&config, &window);
        auto *card = window.findChild<QPushButton *>(prefix + QStringLiteral("MetricCard"));
        auto *pages = window.findChild<QStackedWidget *>(QStringLiteral("Content"));
        auto *navigation = window.findChild<QListWidget *>(QStringLiteral("Navigation"));
        QVERIFY(card && pages && navigation);
        QVERIFY(!card->accessibleName().isEmpty());
        QVERIFY(!card->accessibleDescription().isEmpty());
        QVERIFY(card->focusPolicy() & Qt::TabFocus);
        window.resize(760, 600);
        window.show();
        for (const auto &suffix : {QStringLiteral("Icon"), QStringLiteral("Caption"), QStringLiteral("Value")}) {
            window.setCurrentPage(0);
            auto *part = card->findChild<QLabel *>(prefix + suffix);
            QVERIFY(part);
            const QPoint point = part->mapTo(&window, part->rect().center());
            QCOMPARE(window.childAt(point), static_cast<QWidget *>(card));
            QTest::mouseClick(card, Qt::LeftButton, Qt::NoModifier, card->mapFrom(&window, point));
            QCOMPARE(pages->currentIndex(), destination);
            QCOMPARE(navigation->currentRow(), destination);
        }
        for (const auto key : {Qt::Key_Space, Qt::Key_Return}) {
            window.setCurrentPage(0);
            card->setFocus(Qt::TabFocusReason);
            QCOMPARE(window.focusWidget(), static_cast<QWidget *>(card));
            QTest::keyClick(card, key);
            QCOMPARE(pages->currentIndex(), destination);
        }
    }

    void remoteHttpLoginBlocksCredentials()
    {
        WarehouseServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl("http://warehouse.invalid:8000");
        ApiClient api(&config);
        // Keep the remote URL in the client while routing the request to a local test server.
        auto *network = api.findChild<QNetworkAccessManager *>();
        QVERIFY(network);
        network->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", server.serverPort()));
        AccountDialog dialog(&api);
        dialog.show();
        auto *login = dialog.findChild<QLineEdit *>("accountLogin");
        auto *password = dialog.findChild<QLineEdit *>("accountPassword");
        auto *submit = dialog.findChild<QPushButton *>("accountSubmit");
        auto *warning = dialog.findChild<QLabel *>("httpWarning");
        QVERIFY(login && password && submit && warning);
        QVERIFY(!login->isEnabled() && !password->isEnabled() && !submit->isEnabled());
        QVERIFY(warning->isVisible());
        submit->click();
        QCOMPARE(server.requests.value("/auth/login"), 0);
        QVERIFY(!api.signedIn());
    }

    void privateHttpLogin()
    {
        WarehouseServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl("http://192.168.31.77:8000");
        ApiClient api(&config);
        auto *network = api.findChild<QNetworkAccessManager *>();
        QVERIFY(network);
        network->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", server.serverPort()));
        AccountDialog dialog(&api);
        dialog.show();
        auto *login = dialog.findChild<QLineEdit *>("accountLogin");
        auto *password = dialog.findChild<QLineEdit *>("accountPassword");
        auto *submit = dialog.findChild<QPushButton *>("accountSubmit");
        auto *warning = dialog.findChild<QLabel *>("httpWarning");
        QVERIFY(login && password && submit && warning);
        QVERIFY(warning->isVisible());
#ifdef SMARTWH_ALLOW_LAN_HTTP
        QVERIFY(login->isEnabled() && password->isEnabled() && submit->isEnabled());
        QVERIFY(warning->text().contains("не шифрует"));
        login->setText("tester");
        password->setText("test-only-password");
        submit->click();
        QTRY_VERIFY(api.signedIn());
        QCOMPARE(server.requests.value("/auth/login"), 1);
        QCOMPARE(server.loginBody.value("login").toString(), QStringLiteral("tester"));
        QCOMPARE(server.loginBody.value("password").toString(), QStringLiteral("test-only-password"));
        auto *reply = api.get("log");
        QTRY_VERIFY(reply->isFinished());
        QCOMPARE(reply->request().rawHeader("Authorization"), QByteArray("Bearer test-session"));
        reply->deleteLater();
#else
        QVERIFY(!login->isEnabled() && !password->isEnabled() && !submit->isEnabled());
#endif
    }

    void localAndHttpsLoginDoNotWarn()
    {
        for (const auto *address : {"http://127.0.0.1:8000", "http://localhost", "http://[::1]",
                                    "https://warehouse.invalid"}) {
            AppConfig config;
            config.setBaseUrl(address);
            ApiClient api(&config);
            AccountDialog dialog(&api);
            dialog.show();
            auto *warning = dialog.findChild<QLabel *>("httpWarning");
            auto *submit = dialog.findChild<QPushButton *>("accountSubmit");
            QVERIFY(warning && !warning->isVisible());
            QVERIFY(submit && submit->isEnabled());
        }
    }

    void employeesDirectoryDropsLateRepliesAfterLogout()
    {
        WarehouseServer server;
        server.holdEmployees = true;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        MainWindow window;
        MainController controller(&config, &window);
        auto *api = controller.findChild<ApiClient *>();
        auto *navigation = window.findChild<QPushButton *>("employeesButton");
        auto *table = window.findChild<QTableWidget *>("EmployeesTable");
        auto *issue = window.findChild<QPushButton *>("addEmployeeButton");
        QVERIFY(api && navigation && table && issue);
        window.show();
        navigation->click();
        QVERIFY(!issue->isVisible());
        QCOMPARE(server.requests.value("/employees"), 0);

        const QJsonObject session{{"login", "tester"}, {"expires_at", QDateTime::currentDateTimeUtc().addSecs(3600).toString(Qt::ISODate)}, {"token", "admin-session"}, {"name", "Администратор"}, {"role", "admin"}};
        QVERIFY(api->setSession(session));
        QTRY_VERIFY(server.pendingEmployees);
        QNetworkReply *directoryRequest = nullptr;
        for (auto *reply : api->findChildren<QNetworkReply *>()) {
            if (reply->url().path() == QStringLiteral("/employees"))
                directoryRequest = reply;
        }
        QVERIFY(directoryRequest);
        QSignalSpy finished(directoryRequest, &QNetworkReply::finished);
        api->clearSession();
        if (server.pendingEmployees)
            server.replyEmployees(server.pendingEmployees);
        QTRY_COMPARE(finished.count(), 1);
        QVERIFY(!issue->isVisible());
        QCOMPARE(table->rowCount(), 0);

        server.holdEmployees = false;
        QVERIFY(api->setSession(session));
        QTRY_COMPARE(table->rowCount(), 1);
        QVERIFY(table->item(0, 1));
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("smirnova"));
        api->clearSession();
        QCOMPARE(table->rowCount(), 0);
        QVERIFY(!issue->isVisible());
    }

    void invitationQrAndManualFallback()
    {
        WarehouseServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        MainWindow window;
        MainController controller(&config, &window);
        auto *api = controller.findChild<ApiClient *>();
        auto *employees = window.findChild<QPushButton *>("employeesButton");
        auto *issue = window.findChild<QPushButton *>("addEmployeeButton");
        auto *qr = window.findChild<QLabel *>("invitationQr");
        auto *manual = window.findChild<QLabel *>("invitationCode");
        auto *copy = window.findChild<QPushButton *>("copyCodeButton");
        QVERIFY(api && employees && issue && qr && manual && copy);
        const QJsonObject admin{{"login", "tester"}, {"expires_at", QDateTime::currentDateTimeUtc().addSecs(3600).toString(Qt::ISODate)}, {"token", "test-token"}, {"name", "Администратор"}, {"role", "admin"}};
        QVERIFY(api->setSession(admin));
        window.show();
        employees->click();

        // A 296 x 296 PNG for the test invitation smartwh:invite:v1:ABCD12345678.
        const QString png = QStringLiteral(
            "iVBORw0KGgoAAAANSUhEUgAAASgAAAEoAQAAAADDfFG0AAABSklEQVR42u2ay27AIAwEV/3/f6aq8GMh0ObYqkMu"
            "yPJpZK8XKxpvjsgiiyyyfmeW5olAhDz6oTfnP2Sp0WqSm7CWKLx2Xl8XRXXNqywKrxuvEayCGLx+qq9QMXi90S8F"
            "qOxI9OvCK67bx3y88Gp3sbZhHXjt/ZhjsaprODN47f1YxMqo9qCE196PYVKT1ghg1Zfw2nhJy4Cc5Lol4fXwX0Pu"
            "75U9Sj/e9D7rLNWrKw5eB17mutK09tMbXrv/Srs6ylLgv77xE9mSVVWqALxOfsJGYqqXVO9veD31q01qSH0OTng9"
            "9csMvW8ohH7d/UQ/gbRsLOB120/IvKtqaMLrtv8qfe/9PX713I+1uk9nn7aC+jq/H7WYel/qwOvGS7aIXiw/vM71"
            "5YxkDyN4HfXLl1/yvwrgdZyPcvPlO3x4Hf0Xf96QRRZZfyjrE0m0v3PU8vvJAAAAAElFTkSuQmCC");
        server.invitation = {{"code", "ABCD12345678"}, {"qr_png_base64", png},
            {"expires_at", QDateTime::currentDateTimeUtc().addSecs(3600).toString(Qt::ISODate)}};
        issue->click();
        QTRY_VERIFY(qr->isVisible());
        QCOMPARE(manual->text(), QStringLiteral("ABCD 1234 5678"));
        const QImage rendered = qr->grab().toImage();
        auto &theme = Theme::instance();
        const auto initialMode = theme.mode();
        theme.toggle();
        QCOMPARE(qr->grab().toImage(), rendered);
        theme.setMode(initialMode);
        const QImage original = QImage::fromData(QByteArray::fromBase64(png.toLatin1()), "png");
        QCOMPARE(original.size(), QSize(296, 296));
        const int pitch = rendered.width() / 37;
        const int offset = (rendered.width() - 37 * pitch) / 2;
        QCOMPARE(rendered.pixelColor(0, 0), QColor(Qt::white));
        for (int row = 0; row < 37; ++row) {
            for (int column = 0; column < 37; ++column) {
                const QColor expected = original.pixelColor(column * 8, row * 8);
                const QPoint topLeft(offset + column * pitch, offset + row * pitch);
                QCOMPARE(rendered.pixelColor(topLeft), expected);
                QCOMPARE(rendered.pixelColor(topLeft + QPoint(pitch - 1, pitch - 1)), expected);
            }
        }

        for (const QString &unavailable : {QString(), QStringLiteral("broken!"), QString(70 * 1024, 'A')}) {
            if (unavailable.isEmpty())
                server.invitation.remove("qr_png_base64");
            else
                server.invitation["qr_png_base64"] = unavailable;
            issue->click();
            QVERIFY(!qr->isVisible());
            QTRY_VERIFY(manual->isVisible());
            QCOMPARE(manual->text(), QStringLiteral("ABCD 1234 5678"));
            QVERIFY(!qr->isVisible());
            QVERIFY(copy->isVisible());
        }

        server.invitation["qr_png_base64"] = png;
        issue->click();
        QTRY_VERIFY(qr->isVisible());
        api->clearSession();
        QVERIFY(!qr->isVisible());
        QVERIFY(!manual->isVisible());

        QVERIFY(api->setSession(admin));
        server.invitation["expires_at"] = QDateTime::currentDateTimeUtc().addSecs(3).toString(Qt::ISODateWithMs);
        issue->click();
        QTRY_VERIFY(qr->isVisible());
        QTRY_VERIFY(!qr->isVisible());
        QVERIFY(!manual->isVisible());
    }

    void homeJournalShowsAllLoadedEntries()
    {
        AppConfig config;
        MainWindow window;
        MainController controller(&config, &window);
        auto *source = controller.findChild<LogTableModel *>();
        auto *home = window.findChild<QTableView *>(QStringLiteral("RecentTable"));
        auto *journal = window.findChild<QTableView *>(QStringLiteral("JournalTable"));
        auto *empty = window.findChild<QLabel *>(QStringLiteral("recentEmptyLabel"));
        QVERIFY(source && home && journal && empty);
        QVERIFY(home->isHidden());
        QVERIFY(!empty->isHidden());

        QList<LogEntry> entries;
        for (int i = 1; i <= 12; ++i) {
            LogEntry entry;
            entry.id = QString::number(i);
            entry.productName = QStringLiteral("Товар %1").arg(i);
            entry.fromAddress = QStringLiteral("A-1-1");
            entry.toAddress = QStringLiteral("A-2-2");
            entry.quantity = i;
            entry.timestamp = QDateTime::fromSecsSinceEpoch(1700000000 + i);
            entries.append(entry);
        }
        source->setEntries(entries);
        QVERIFY(!home->isHidden());
        QVERIFY(empty->isHidden());
        QCOMPARE(home->model()->rowCount(), 12);
        QCOMPARE(home->model()->columnCount(), 7);
        for (int row = 0; row < entries.size(); ++row) {
            for (int column = 0; column < home->model()->columnCount(); ++column) {
                QCOMPARE(home->model()->index(row, column).data(),
                         journal->model()->index(row, column).data());
            }
        }
        entries.last().employeeName = QStringLiteral("Анна");
        source->setEntries(entries);
        QCOMPARE(journal->model()->index(0, 6).data().toString(), QStringLiteral("Анна"));
        home->sortByColumn(5, Qt::AscendingOrder);
        QCOMPARE(home->model()->index(0, 5).data().toInt(), 1);
        QCOMPARE(journal->model()->index(0, 5).data().toInt(), 12);
        entries.last().quantity = 0;
        source->setEntries(entries);
        QCOMPARE(home->model()->index(0, 5).data().toInt(), 0);
        QCOMPARE(journal->model()->index(0, 5).data().toInt(), 0);
        source->setEntries({});
        QVERIFY(home->isHidden());
        QVERIFY(!empty->isHidden());
    }

    void mapLabelsAlignAcrossUnevenBanks()
    {
        WarehouseMap map;
        for (const auto &name : {QStringLiteral("A"), QStringLiteral("B")}) {
            WarehouseZone zone;
            zone.name = name;
            for (int column = 1; column <= 20; ++column) {
                WarehouseCell cell;
                cell.zone = name;
                cell.aisle = 1;
                cell.column = column;
                cell.address = QStringLiteral("%1-1-%2").arg(name).arg(column);
                zone.cells.append(cell);
            }
            map.zones.append(zone);
        }

        const auto overview = WarehouseLayoutEngine::build(map);
        QCOMPARE(overview.labels.size(), 2);
        QVERIFY(overview.banks.first().rect.top() != overview.banks.last().rect.top());
        QCOMPARE(overview.labels.first().anchor.y(), overview.labels.last().anchor.y());

        const auto wrapped = WarehouseLayoutEngine::build(map, 8, 2);
        QCOMPARE(wrapped.labels.size(), 4);
        const auto &left = wrapped.labels.at(1);
        const auto &right = wrapped.labels.at(2);
        QCOMPARE(left.zone, QStringLiteral("A"));
        QCOMPARE(right.zone, QStringLiteral("B"));
        QCOMPARE(left.anchor.y(), right.anchor.y());
        QCOMPARE(left.anchor.x(), wrapped.banks.at(2).rect.center().x());
        QCOMPARE(right.anchor.x(), wrapped.banks.at(3).rect.center().x());
        QVERIFY(wrapped.labels.first().anchor.y() < left.anchor.y());
        QVERIFY(right.anchor.y() < wrapped.labels.last().anchor.y());
    }

    void mapLabelScalesWithZoom()
    {
        WarehouseZone zone;
        zone.name = QStringLiteral("A");
        WarehouseCell cell;
        cell.zone = zone.name;
        cell.column = 1;
        cell.aisle = 1;
        cell.address = QStringLiteral("A-1-1");
        zone.cells.append(cell);
        WarehouseMap map;
        map.zones.append(zone);
        WarehouseMapModel model;
        WarehouseMapWidget widget;
        widget.resize(820, 500);
        widget.setModel(&model);

        // Only the zone name changes between these renders. Its pixels locate the label.
        const auto labelInk = [&] {
            auto render = [&](const QString &name) {
                map.zones[0].name = name;
                map.zones[0].cells[0].zone = name;
                model.setMap(map);
                QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::transparent);
                widget.render(&image);
                return image;
            };
            const QImage a = render(QStringLiteral("A"));
            const QImage b = render(QStringLiteral("B"));
            QRect ink;
            for (int y = 0; y < a.height(); ++y) {
                const auto *left = reinterpret_cast<const QRgb *>(a.constScanLine(y));
                const auto *right = reinterpret_cast<const QRgb *>(b.constScanLine(y));
                for (int x = 0; x < a.width(); ++x) {
                    if (left[x] != right[x])
                        ink |= QRect(x, y, 1, 1);
                }
            }
            return ink;
        };
        const QRect overview = labelInk();
        QVERIFY(!overview.isEmpty());
        const QPoint anchor = overview.center();
        const auto scroll = [&](int delta) {
            QWheelEvent wheel(anchor, widget.mapToGlobal(anchor), {}, QPoint(0, delta),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(&widget, &wheel);
            QVERIFY(wheel.isAccepted());
        };
        scroll(480);
        QVERIFY(labelInk().height() >= overview.height() * 2);
        scroll(-480);
        QCOMPARE(labelInk(), overview);
    }

    void statusMessagesDoNotReserveWindowSpace()
    {
        MainWindow window;
        window.show();
        QApplication::processEvents();
        QVERIFY(!window.findChild<QStatusBar *>());
        auto *message = window.findChild<QLabel *>(QStringLiteral("StatusMessage"));
        QVERIFY(message);
        QVERIFY(!message->isVisible());
        const QRect content = window.centralWidget()->geometry();
        QCOMPARE(content.bottom(), window.contentsRect().bottom());

        window.showStatusMessage(QStringLiteral("Подтверждаю задание…"), 0);
        QVERIFY(message->isVisible());
        QCOMPARE(window.centralWidget()->geometry(), content);
        window.showStatusMessage(QStringLiteral("Задание подтверждено"), 100);
        QCOMPARE(message->text(), QStringLiteral("Задание подтверждено"));
        QVERIFY(window.rect().contains(message->geometry()));
        QTRY_VERIFY(!message->isVisible());
        QCOMPARE(window.centralWidget()->geometry(), content);
    }

    void replacingNotificationReversesFadeAndRestartsLifetime()
    {
        MainWindow window;
        window.show();
        auto *message = window.findChild<QLabel *>(QStringLiteral("StatusMessage"));
        QVERIFY(message);
        auto *fade = message->findChild<QPropertyAnimation *>();
        auto *opacity = qobject_cast<QGraphicsOpacityEffect *>(message->graphicsEffect());
        QVERIFY(fade && opacity);
        Theme::instance().setReducedMotion(false);
        QSignalSpy finished(fade, &QPropertyAnimation::finished);

        window.showStatusMessage(QStringLiteral("Первая операция"), 0);
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(opacity->opacity(), 1.0);
        window.showStatusMessage({}, 0);
        fade->setCurrentTime(fade->duration() / 2);
        const qreal midway = opacity->opacity();
        QVERIFY(midway > 0.0 && midway < 1.0);
        window.showStatusMessage(QStringLiteral("Новая операция"), 0);
        QCOMPARE(fade->startValue().toReal(), midway);
        QCOMPARE(message->text(), QStringLiteral("Новая операция"));
        QTRY_COMPARE(finished.count(), 2);
        QVERIFY(message->isVisible());
        QCOMPARE(opacity->opacity(), 1.0);

        auto *timeout = message->findChild<QTimer *>();
        QVERIFY(timeout);
        window.showStatusMessage(QStringLiteral("Скрыть позже"), 60000);
        QVERIFY(timeout->isActive());
        window.showStatusMessage(QStringLiteral("Оставить до замены"), 0);
        QVERIFY(!timeout->isActive());
        QCOMPARE(fade->state(), QAbstractAnimation::Stopped);
        window.showStatusMessage({});
        Theme::instance().setReducedMotion(true);
        QVERIFY(!message->isVisible());
        QCOMPARE(fade->state(), QAbstractAnimation::Stopped);
        window.showStatusMessage(QStringLiteral("Сразу видно"), 0);
        QVERIFY(message->isVisible());
        QCOMPARE(opacity->opacity(), 1.0);
        window.showStatusMessage({});
        QVERIFY(!message->isVisible());
        Theme::instance().setReducedMotion(false);
    }

    void pagesFitAfterWindowResize()
    {
        AppConfig config;
        MainWindow window;
        MainController controller(&config, &window);
        auto *pages = window.findChild<QStackedWidget *>(QStringLiteral("Content"));
        QVERIFY(pages);
        window.show();
        for (const QSize size : {QSize(1380, 860), QSize(760, 480), QSize(1380, 860)}) {
            window.resize(size);
            for (int i = 0; i < pages->count(); ++i) {
                window.setCurrentPage(i);
                auto *page = qobject_cast<QScrollArea *>(pages->currentWidget());
                QVERIFY(page);
                QApplication::processEvents();
                QCOMPARE(page->horizontalScrollBar()->maximum(), 0);
            }
        }
    }

    void headerClicksSortQuantitiesAndKeepTheSelectedSku()
    {
        ProductTableModel model;
        ProductsPage page;
        page.setProductsModel(&model);
        Product small, large;
        small.sku = "S2";
        small.unit = "шт.";
        small.total = 2;
        large.sku = "S10";
        large.unit = "шт.";
        large.total = 10;
        model.setProducts({large, small});
        page.resize(1024, 600);
        page.show();
        QApplication::processEvents();
        QVERIFY(page.selectProductBySku(large.sku));
        auto *table = page.findChild<QTableView *>("ProductsTable");
        QVERIFY(table && table->isSortingEnabled());
        auto *header = table->horizontalHeader();
        const int col = 3;
        const QPoint pos(header->sectionViewportPosition(col) + header->sectionSize(col) / 2,
                         header->height() / 2);
        QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, pos);
        QCOMPARE(header->sortIndicatorSection(), col);
        const auto firstOrder = header->sortIndicatorOrder();
        auto firstSku = [&] { return table->model()->index(0, 0).data(ModelRoles::IdRole).toString(); };
        QCOMPARE(firstSku(), firstOrder == Qt::AscendingOrder ? small.sku : large.sku);
        QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, pos);
        QVERIFY(header->sortIndicatorOrder() != firstOrder);
        QCOMPARE(firstSku(), firstOrder == Qt::AscendingOrder ? large.sku : small.sku);
        QCOMPARE(page.selectedProductSku(), large.sku);

        model.setStockTotals({{small.sku, 99}, {large.sku, 1}});
        QCOMPARE(firstSku(), firstOrder == Qt::AscendingOrder ? small.sku : large.sku);
        QCOMPARE(page.selectedProductSku(), large.sku);
    }

    void sortedTaskActionsUseVisibleTask()
    {
        TaskTableModel model;
        TasksPage page;
        page.setTasksModel(&model);
        Task recent, older;
        recent.id = "10";
        recent.createdAt = QDateTime::fromString("2026-02-01T10:00:00Z", Qt::ISODate);
        older.id = "2";
        older.createdAt = recent.createdAt.addDays(-1);
        model.setTasks({recent, older});
        auto *table = page.findChild<QTableView *>("TasksTable");
        auto *confirm = page.findChild<QPushButton *>("confirmButton");
        QVERIFY(table && confirm);
        table->sortByColumn(7, Qt::AscendingOrder);
        QCOMPARE(table->model()->index(0, 0).data(ModelRoles::IdRole).toString(), older.id);
        QVERIFY(page.selectTaskById(older.id));
        QSignalSpy requested(&page, &TasksPage::confirmRequested);
        confirm->click();
        QCOMPARE(requested.count(), 1);
        QCOMPARE(requested.takeFirst().first().toString(), older.id);
    }

    void sidebarUsesAvailableDesktopWidth()
    {
        QSettings().remove(QStringLiteral("ui/sidebarExpanded"));
        MainWindow window;
        window.resize(760, 480);
        window.show();
        auto *bar = window.findChild<QFrame *>("Sidebar");
        auto *toggle = window.findChild<QPushButton *>("SidebarToggle");
        QVERIFY(bar && toggle);
        QTRY_COMPARE(bar->width(), 72);
        QVERIFY(toggle->isHidden());
        window.showFullScreen();
        QTRY_VERIFY(window.isFullScreen());
        QApplication::processEvents();
        const bool canExpand = window.width() >= 1160;
        QTRY_COMPARE(bar->width(), canExpand ? 244 : 72);
        QCOMPARE(toggle->isVisible(), canExpand);
        window.showNormal();
        window.resize(760, 480);
        QTRY_COMPARE(bar->width(), 72);
        QVERIFY(toggle->isHidden());
    }

    void sidebarAdaptsAndRemembersWidePreference()
    {
        const QString key = QStringLiteral("ui/sidebarExpanded");
        QSettings settings;
        settings.remove(key);
        Theme::instance().setReducedMotion(true);
        MainWindow window;
        window.addPage(QStringLiteral("Главная"), new QWidget);
        auto *employeesPage = new QWidget;
        window.addEmployeesPage(employeesPage);
        window.resize(1280, 700);
        window.show();
        auto *bar = window.findChild<QFrame *>("Sidebar");
        auto *toggle = window.findChild<QPushButton *>("SidebarToggle");
        QVERIFY(bar && toggle);
        auto *employees = bar->findChild<QPushButton *>("employeesButton");
        auto *settingsButton = bar->findChild<QPushButton *>("settingsButton");
        auto *navigation = window.findChild<QListWidget *>("Navigation");
        QVERIFY(employees && settingsButton && navigation);
        QCOMPARE(bar->layout()->indexOf(employees), bar->layout()->indexOf(settingsButton) + 1);
        QCOMPARE(employees->text(), QStringLiteral("Сотрудники"));
        QVERIFY(!employees->icon().isNull());
        employees->click();
        QVERIFY(employeesPage->isVisible());
        QVERIFY(employees->isChecked());
        QCOMPARE(navigation->currentRow(), -1);
        QVERIFY(navigation->selectedItems().isEmpty());
        employees->click();
        QVERIFY(employees->isChecked());
        navigation->setCurrentRow(0);
        QVERIFY(!employeesPage->isVisible());
        QVERIFY(!employees->isChecked());
        QCOMPARE(bar->width(), 244);

        window.resize(1119, 700);
        QCOMPARE(bar->width(), 72);
        QVERIFY(toggle->isHidden() && toggle->shortcut().isEmpty());
        QVERIFY(employees->text().isEmpty());
        QCOMPARE(employees->accessibleName(), QStringLiteral("Сотрудники"));
        QCOMPARE(employees->toolTip(), employees->accessibleName());
        employees->click();
        QVERIFY(employeesPage->isVisible());
        QVERIFY(employees->isChecked());
        QVERIFY(!settings.contains(key));
        window.resize(1159, 700);
        QCOMPARE(bar->width(), 72);
        window.resize(1160, 700);
        QCOMPARE(bar->width(), 244);
        QCOMPARE(employees->text(), QStringLiteral("Сотрудники"));
        window.setCurrentPage(0);
        QCOMPARE(navigation->currentRow(), 0);
        QVERIFY(!employees->isChecked());
        QVERIFY(toggle->isVisible());
        QCOMPARE(toggle->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_B));
        window.resize(1120, 700);
        QCOMPARE(bar->width(), 244);

        toggle->click();
        QCOMPARE(bar->width(), 72);
        QCOMPARE(settings.value(key).toBool(), false);
        window.resize(1000, 700);
        window.resize(1280, 700);
        QCOMPARE(bar->width(), 72);
        QVERIFY(toggle->isVisible());

        MainWindow reopened;
        reopened.resize(1280, 700);
        reopened.show();
        auto *restored = reopened.findChild<QFrame *>("Sidebar");
        auto *restoreToggle = reopened.findChild<QPushButton *>("SidebarToggle");
        QVERIFY(restored && restoreToggle);
        QCOMPARE(restored->width(), 72);
        restoreToggle->click();
        QCOMPARE(settings.value(key).toBool(), true);
        QCOMPARE(restored->width(), 244);
        settings.remove(key);
        Theme::instance().setReducedMotion(false);
    }

    void slidingSidebarKeepsContentAndIconsAligned()
    {
        QSettings().remove(QStringLiteral("ui/sidebarExpanded"));
        Theme::instance().setReducedMotion(false);
        MainWindow window;
        auto *page = new QWidget;
        auto *action = new QPushButton(QStringLiteral("Открыть товар"), page);
        action->setGeometry(350, 60, 160, 40);
        window.addPage(QStringLiteral("Склад"), page);
        window.addPage(QStringLiteral("Задания"), new QWidget);
        window.resize(1280, 700);
        window.show();
        auto *menu = window.findChild<QPushButton *>("SidebarToggle");
        auto *animation = window.findChild<QVariantAnimation *>("SidebarWidthAnimation");
        auto *bar = window.findChild<QFrame *>("Sidebar");
        auto *logo = window.findChild<QLabel *>("BrandLogo");
        auto *navigation = window.findChild<QListWidget *>("Navigation");
        auto *settings = window.findChild<QPushButton *>("settingsButton");
        QVERIFY(menu && animation && bar && logo && navigation && settings);

        // Mark the actual painted icons, since the containing widgets change width.
        QPixmap marker(18, 18);
        marker.fill(Qt::magenta);
        QIcon icon(marker);
        icon.addPixmap(marker, QIcon::Selected);
        icon.addPixmap(marker, QIcon::Active);
        navigation->item(0)->setIcon(icon);
        settings->setIcon(icon);
        const auto iconPosition = [](QWidget *widget) {
            const QImage image = widget->grab().toImage();
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    if (image.pixelColor(x, y) == QColor(Qt::magenta))
                        return QPoint(x, y);
            return QPoint(-1, -1);
        };
        const QPoint navIcon = iconPosition(navigation);
        const QPoint settingsIcon = iconPosition(settings);
        QVERIFY(navIcon.x() >= 0 && settingsIcon.x() >= 0);
        const QPoint logoPosition = logo->pos();
        const int actionInset = action->mapTo(&window, QPoint()).x() - bar->width();
        const int toggleInset = menu->mapTo(&window, QPoint()).x() - bar->width();

        for (const int target : {72, 244}) {
            menu->click();
            animation->pause();
            for (const int time : {0, 16, 48, 80, 120, 144, 160}) {
                animation->setCurrentTime(time);
                QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
                QCOMPARE(action->mapTo(&window, QPoint()).x(), bar->width() + actionInset);
                QCOMPARE(menu->mapTo(&window, QPoint()).x(), bar->width() + toggleInset);
                QCOMPARE(logo->pos(), logoPosition);
                QCOMPARE(iconPosition(navigation), navIcon);
                QCOMPARE(iconPosition(settings), settingsIcon);
                QCOMPARE(window.childAt(action->mapTo(&window, action->rect().center())),
                         static_cast<QWidget *>(action));
                QCOMPARE(window.childAt(menu->mapTo(&window, menu->rect().center())),
                         static_cast<QWidget *>(menu));
            }
            QCOMPARE(bar->width(), target);
        }
        // A navigation click during the slide must not force its geometry to the endpoint.
        menu->click();
        animation->setCurrentTime(60);
        const int currentWidth = bar->width();
        window.setCurrentPage(1);
        QCOMPARE(bar->width(), currentWidth);
        QCOMPARE(animation->state(), QAbstractAnimation::Running);
        animation->setCurrentTime(animation->duration());
        QCOMPARE(bar->width(), 72);
        QSettings().remove(QStringLiteral("ui/sidebarExpanded"));
    }

    void sidebarReversesFromCurrentWidthAndFinishesWithReducedMotion()
    {
        QSettings().remove(QStringLiteral("ui/sidebarExpanded"));
        Theme::instance().setReducedMotion(false);
        MainWindow window;
        auto *page = new QWidget;
        window.addPage(QStringLiteral("Журнал"), page);
        window.resize(1000, 600);
        window.show();
        auto *bar = window.findChild<QFrame *>("Sidebar");
        auto *toggle = window.findChild<QPushButton *>("SidebarToggle");
        auto *navigation = window.findChild<QListWidget *>("Navigation");
        auto *search = window.findChild<QLineEdit *>("GlobalSearch");
        auto *animation = window.findChild<QVariantAnimation *>("SidebarWidthAnimation");
        QVERIFY(bar && toggle && navigation && search && animation);
        QCOMPARE(bar->width(), 72);
        QCOMPARE(animation->state(), QAbstractAnimation::Stopped);
        search->setFocus();
        search->setText(QStringLiteral("кабель"));

        window.resize(1280, 600);
        QCOMPARE(animation->state(), QAbstractAnimation::Running);
        animation->setCurrentTime(animation->duration() / 2);
        const int inFlight = bar->width();
        QVERIFY(inFlight > 72 && inFlight < 244);
        QCOMPARE(navigation->item(0)->text(), QString());
        QCOMPARE(navigation->item(0)->data(Qt::AccessibleTextRole).toString(), QStringLiteral("Журнал"));
        toggle->click();
        QCOMPARE(animation->startValue().toInt(), inFlight);
        QCOMPARE(animation->endValue().toInt(), 72);
        QCOMPARE(bar->width(), inFlight);
        QSignalSpy finished(animation, &QVariantAnimation::finished);
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(bar->width(), 72);

        toggle->click();
        QCOMPARE(animation->state(), QAbstractAnimation::Running);
        Theme::instance().setReducedMotion(true);
        QCOMPARE(bar->width(), 244);
        QCOMPARE(navigation->item(0)->text(), QStringLiteral("Журнал"));
        QCOMPARE(animation->state(), QAbstractAnimation::Stopped);
        QCOMPARE(window.focusWidget(), static_cast<QWidget *>(search));
        QCOMPARE(search->text(), QStringLiteral("кабель"));
        QCOMPARE(navigation->currentRow(), 0);
        Theme::instance().setReducedMotion(false);
        QSettings().remove(QStringLiteral("ui/sidebarExpanded"));
    }

    void pickRequiresEnteredBarcode()
    {
        Task task;
        task.type = TaskType::Pick;
        task.barcode = QStringLiteral("2000000000015");
        task.quantity = 4;
        ConfirmDialog dialog(task);
        auto *barcode = dialog.findChild<QLineEdit *>(QStringLiteral("CodeInput"));
        auto *quantity = dialog.findChild<QSpinBox *>(QStringLiteral("actualQuantity"));
        QVERIFY(barcode);
        QVERIFY(quantity);
        QVERIFY(barcode->text().isEmpty());
        QCOMPARE(dialog.focusWidget(), barcode);
        QCOMPARE(quantity->maximum(), task.quantity);
        barcode->setText(task.barcode);
        QCOMPARE(dialog.scannedCode(), task.barcode);
    }

    void mapTaskIgnoresCatalogFilterAndUsesPagedCatalog()
    {
        WarehouseServer server;
        server.productCount = 501;
        QVERIFY2(server.listen(QHostAddress::LocalHost), qPrintable(server.errorString()));
        AppConfig config;
        config.setBaseUrl(server.url());
        config.save();
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        controller.start();

        auto *products = window.findChild<QTableView *>(QStringLiteral("ProductsTable"));
        auto *search = window.findChild<QLineEdit *>(QStringLiteral("ProductSearch"));
        auto *map = window.findChild<MapPage *>();
        QVERIFY(products);
        QVERIFY(search);
        QVERIFY(map);
        QTRY_COMPARE(products->model()->rowCount(), 501);
        QCOMPARE(server.offsets, (QList<int>{0, 500}));
        QTRY_COMPARE(products->model()->index(0, 3).data().toString(), QStringLiteral("7 шт."));

        window.setCurrentPage(1);
        search->setText(QStringLiteral("Редкая категория"));
        QTRY_COMPARE(products->model()->rowCount(), 1);
        QCOMPARE(products->model()->index(0, 0).data().toString(), QStringLiteral("SKU-500"));

        window.setCurrentPage(2);
        auto *address = map->findChild<QLineEdit *>(QStringLiteral("addressSearch"));
        auto *pick = map->findChild<QPushButton *>(QStringLiteral("pickButton"));
        QVERIFY(address);
        QVERIFY(pick);
        address->setText(QStringLiteral("a-1-1"));
        QTest::keyClick(address, Qt::Key_Return);
        QTRY_VERIFY(pick->isEnabled());

        QString sku;
        QTimer inspectDialog;
        inspectDialog.setSingleShot(true);
        connect(&inspectDialog, &QTimer::timeout, &window, [&sku] {
            auto *dialog = qobject_cast<TaskDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            if (const auto *product = dialog->findChild<QComboBox *>(QStringLiteral("product")))
                sku = product->currentData().toString();
            dialog->reject();
        });
        inspectDialog.start(0);
        pick->click();
        inspectDialog.stop();
        QCOMPARE(sku, QStringLiteral("SKU-0"));
    }

    void placementProductPickerStaysOpenWhileSuggestionsArrive()
    {
        WarehouseServer server;
        QVERIFY2(server.listen(QHostAddress::LocalHost), qPrintable(server.errorString()));
        AppConfig config;
        config.setBaseUrl(server.url());
        ApiClient api(&config);
        QList<Product> products;
        for (int i = 0; i < 100; ++i) {
            Product product;
            product.sku = QStringLiteral("SKU-%1").arg(i);
            product.name = QStringLiteral("Товар %1").arg(i);
            products.append(product);
        }
        TaskDialog dialog(products, {}, {}, {}, nullptr, &api);
        dialog.show();
        auto *product = dialog.findChild<QComboBox *>(QStringLiteral("product"));
        auto *suggestions = dialog.findChild<QComboBox *>(QStringLiteral("suggestions"));
        QVERIFY(product);
        QVERIFY(suggestions);
        QTest::mouseClick(product, Qt::LeftButton);
        auto *picker = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(picker && picker != &dialog);
        auto *search = picker->findChild<QLineEdit *>();
        auto *list = picker->findChild<QListView *>();
        QVERIFY(list);
        QVERIFY(search);
        QCOMPARE(list->model()->rowCount(), 100);
        QTRY_VERIFY(server.pendingSuggestion);
        server.replySuggestion(server.pendingSuggestion, QStringLiteral("A-1-2"));
        QTRY_COMPARE(suggestions->count(), 2);
        QCOMPARE(QApplication::activeModalWidget(), picker);
        QTest::keyClicks(search, "sku-85");
        QCOMPARE(list->model()->rowCount(), 1);
        QTest::keyClick(search, Qt::Key_Return);
        QCOMPARE(dialog.draft().sku, QStringLiteral("SKU-85"));

        QTest::keyClick(product, Qt::Key_Space);
        picker = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(picker && picker != &dialog);
        list = picker->findChild<QListView *>();
        QVERIFY(list);
        const QModelIndex next = list->model()->index(86, 0);
        list->scrollTo(next);
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                          list->visualRect(next).center());
        auto *buttons = picker->findChild<QDialogButtonBox *>();
        QVERIFY(buttons);
        QTest::mouseClick(buttons->button(QDialogButtonBox::Ok), Qt::LeftButton);
        QCOMPARE(dialog.draft().sku, QStringLiteral("SKU-86"));
    }

    void placementUsesTheLatestQuantity()
    {
        WarehouseServer server;
        QVERIFY2(server.listen(QHostAddress::LocalHost), qPrintable(server.errorString()));
        AppConfig config;
        config.setBaseUrl(server.url());
        config.save();
        ApiClient api(&config);
        Product product;
        product.sku = QStringLiteral("SKU-0");
        TaskDraft draft;
        draft.type = TaskType::Place;
        draft.sku = product.sku;
        TaskDialog dialog({product}, {}, {{QStringLiteral("A-1-2"), 30}}, draft, nullptr, &api);
        auto *suggestions = dialog.findChild<QComboBox *>(QStringLiteral("suggestions"));
        auto *quantity = dialog.findChild<QSpinBox *>(QStringLiteral("quantity"));
        QVERIFY(suggestions);
        QVERIFY(quantity);
        dialog.show();
        QTRY_VERIFY(server.pendingSuggestion);

        quantity->setValue(2);
        QTRY_COMPARE(suggestions->count(), 2);
        QCOMPARE(suggestions->itemData(1).toString(), QStringLiteral("A-1-2"));
        server.replySuggestion(server.pendingSuggestion, QStringLiteral("A-1-1"));
        QTest::qWait(100);
        QCOMPARE(suggestions->count(), 2);
        QCOMPARE(suggestions->itemData(1).toString(), QStringLiteral("A-1-2"));
        suggestions->setCurrentIndex(1);
        emit suggestions->activated(1);
        QCOMPARE(dialog.draft().toAddress, QStringLiteral("A-1-2"));
    }

    void deleteSelectedTask_data()
    {
        QTest::addColumn<QString>("status");
        QTest::addColumn<bool>("already");
        QTest::newRow("new") << QStringLiteral("new") << false;
        QTest::newRow("done") << QStringLiteral("done") << false;
        QTest::newRow("cancelled") << QStringLiteral("cancelled") << false;
        QTest::newRow("already-deleted") << QStringLiteral("done") << true;
    }

    void deleteSelectedTask()
    {
        QFETCH(QString, status);
        QFETCH(bool, already);
        WarehouseServer server;
        server.taskStatus = status;
        server.alreadyDeleted = already;
        QVERIFY2(server.listen(QHostAddress::LocalHost), qPrintable(server.errorString()));
        AppConfig config;
        config.setBaseUrl(server.url());
        config.save();
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        controller.start();
        window.setCurrentPage(3);

        auto *table = window.findChild<QTableView *>(QStringLiteral("TasksTable"));
        auto *remove = window.findChild<QPushButton *>(QStringLiteral("deleteButton"));
        QVERIFY(table);
        QVERIFY(remove);
        QTRY_COMPARE(table->model()->rowCount(), 1);
        table->selectRow(0);
        QVERIFY(remove->isEnabled());
        for (auto answer : {QMessageBox::No, QMessageBox::Yes}) {
            QTimer::singleShot(0, &window, [answer] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                auto *button = box->button(answer);
                if (!button)
                    box->reject();
                QVERIFY(button);
                button->click();
            });
            remove->click();
            if (answer == QMessageBox::No) {
                QCOMPARE(table->model()->rowCount(), 1);
                QCOMPARE(server.requests.value(QStringLiteral("/tasks/1")), 0);
            }
        }
        QTRY_COMPARE(table->model()->rowCount(), 0);
        QCOMPARE(server.requests.value(QStringLiteral("/tasks/1")), 1);
        QVERIFY(!remove->isEnabled());
    }

    void unsavedServerDisablesDatasetActions()
    {
        AppConfig config;
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        QVERIFY(!window.findChild<QPushButton *>(QStringLiteral("importDatasetButton")));
        QVERIFY(!window.findChild<QPushButton *>(QStringLiteral("exportDatasetButton")));
        auto *settings = openSettings(window);
        QVERIFY(settings);
        auto *address = settings->findChild<QLineEdit *>(QStringLiteral("baseUrl"));
        auto *importButton = settings->findChild<QPushButton *>(QStringLiteral("importDatasetButton"));
        auto *exportButton = settings->findChild<QPushButton *>(QStringLiteral("exportDatasetButton"));
        auto *target = settings->findChild<QLabel *>(QStringLiteral("datasetServer"));
        auto *hint = settings->findChild<QLabel *>(QStringLiteral("datasetMessage"));
        QVERIFY(address && importButton && exportButton && target && hint);
        QVERIFY(target->text().contains(config.baseUrl()));
        address->setText(config.baseUrl() + QStringLiteral("/new"));
        QVERIFY(!importButton->isEnabled() && !exportButton->isEnabled());
        QVERIFY(hint->isVisible() && hint->text().contains(QStringLiteral("сохраните")));
        address->setText(config.baseUrl());
        QVERIFY(importButton->isEnabled() && exportButton->isEnabled());
        QVERIFY(!hint->isVisible());
    }

    void importFromOneCsvReplacesWarehouseOnlyAfterConfirmation()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QMap<QString, QString> files = {
            {"locations.csv", "location_id,zone,aisle,rack,level,capacity_units,location_type\nA-1-1,A,1,1,1,50,PICK_FACE\n"},
            {"products.csv", "sku,product_name,category,unit,barcode\nSKU-0,Товар,Прочее,шт.,2000000000015\n"},
            {"inventory_initial.csv", "sku,location_id,quantity,lot,updated_at\nSKU-0,A-1-1,12,,\n"}
        };
        for (auto it = files.cbegin(); it != files.cend(); ++it) {
            QFile file(directory.filePath(it.key()));
            QVERIFY(file.open(QIODevice::WriteOnly));
            const auto payload = QByteArray::fromHex("efbbbf") + it.value().toUtf8();
            QCOMPARE(file.write(payload), qint64(payload.size()));
        }

        WarehouseServer server;
        QVERIFY2(server.listen(QHostAddress::LocalHost), qPrintable(server.errorString()));
        AppConfig config;
        config.setBaseUrl(server.url());
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        controller.start();
        auto *settings = openSettings(window);
        QVERIFY(settings);
        auto *importButton = settings->findChild<QPushButton *>(QStringLiteral("importDatasetButton"));
        auto *products = window.findChild<QTableView *>(QStringLiteral("ProductsTable"));
        auto *tasks = window.findChild<QTableView *>(QStringLiteral("TasksTable"));
        QVERIFY(importButton && products && tasks);
        QTRY_COMPARE(products->model()->index(0, 3).data().toString(), QStringLiteral("7 шт."));
        QTRY_COMPARE(tasks->model()->rowCount(), 1);
        for (bool approve : {false, true}) {
            bool fileChosen = false;
            bool confirmationSeen = false;
            QString dialogMessage;
            QTimer advance;
            connect(&advance, &QTimer::timeout, &window, [&] {
                auto *modal = QApplication::activeModalWidget();
                if (auto *picker = qobject_cast<QFileDialog *>(modal)) {
                    if (fileChosen)
                        return;
                    auto *name = picker->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
                    if (!name) {
                        picker->reject();
                        return;
                    }
                    name->setText(directory.filePath(QStringLiteral("products.csv")));
                    fileChosen = true;
                    QMetaObject::invokeMethod(picker, "accept", Qt::QueuedConnection);
                } else if (auto *box = qobject_cast<QMessageBox *>(modal)) {
                    dialogMessage = box->text() + " " + box->informativeText();
                    if (box->objectName() == QStringLiteral("datasetImportConfirmation")) {
                        confirmationSeen = true;
                        if (auto *answer = box->button(approve ? QMessageBox::Yes : QMessageBox::Cancel)) {
                            answer->click();
                            return;
                        }
                    }
                    box->reject();
                }
            });
            QTimer::singleShot(5000, &advance, [] {
                if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
                    dialog->reject();
            });
            advance.start(20);
            importButton->click();
            QVERIFY2(fileChosen, "The file chooser was not shown.");
            QVERIFY2(confirmationSeen, qPrintable(dialogMessage));
            QVERIFY(dialogMessage.contains(server.url()));
            if (!approve) {
                QCOMPARE(server.requests.value("/dataset/import"), 0);
                QCOMPARE(tasks->model()->rowCount(), 1);
            } else {
                QTRY_COMPARE(tasks->model()->rowCount(), 0);
                QTRY_COMPARE(products->model()->index(0, 3).data().toString(), QStringLiteral("12 шт."));
            }
        }
        QCOMPARE(server.requests.value("/dataset/import"), 1);
        const auto csv = server.uploadedDataset.value("csv").toObject();
        QCOMPARE(csv.size(), files.size());
        for (auto it = files.cbegin(); it != files.cend(); ++it)
            QCOMPARE(csv.value(it.key()).toString(), it.value());
        for (const auto &endpoint : {"state", "products", "tasks", "log"})
            QVERIFY(server.requests.value(QStringLiteral("/") + endpoint) >= 2);
    }

    void exportFromSettings_data()
    {
        QTest::addColumn<bool>("cancel");
        QTest::addColumn<bool>("serverError");
        QTest::newRow("cancel") << true << false;
        QTest::newRow("save-json") << false << false;
        QTest::newRow("failed-overwrite") << false << true;
    }

    void exportFromSettings()
    {
        QFETCH(bool, cancel);
        QFETCH(bool, serverError);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("склад.json"));
        const QByteArray original("previous file");
        if (serverError) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(original), qint64(original.size()));
        }

        WarehouseServer server;
        server.rejectExport = serverError;
        server.holdExport = !cancel && !serverError;
        QVERIFY2(server.listen(QHostAddress::LocalHost), qPrintable(server.errorString()));
        AppConfig config;
        config.setBaseUrl(server.url());
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        controller.start();
        auto *settings = openSettings(window);
        QVERIFY(settings);
        auto *button = settings->findChild<QPushButton *>(QStringLiteral("exportDatasetButton"));
        QVERIFY(button);
        QTRY_VERIFY(button->isEnabled());

        bool chooserSeen = false;
        bool warningSeen = false;
        QTimer dialogs;
        connect(&dialogs, &QTimer::timeout, &window, [&] {
            auto *modal = QApplication::activeModalWidget();
            if (auto *picker = qobject_cast<QFileDialog *>(modal)) {
                if (chooserSeen)
                    return;
                chooserSeen = picker->objectName() == QStringLiteral("datasetExportDialog")
                             && picker->acceptMode() == QFileDialog::AcceptSave;
                if (cancel || !chooserSeen) {
                    picker->reject();
                    return;
                }
                // Exercise replacing a chosen file without automating Qt's own overwrite prompt.
                picker->setOption(QFileDialog::DontConfirmOverwrite);
                auto *name = picker->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
                if (!name) {
                    picker->reject();
                    return;
                }
                name->setText(path);
                QMetaObject::invokeMethod(picker, "accept", Qt::QueuedConnection);
            } else if (auto *message = qobject_cast<QMessageBox *>(modal)) {
                warningSeen = true;
                message->accept();
            }
        });
        QTimer::singleShot(5000, &dialogs, [] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
                dialog->reject();
        });
        dialogs.start(20);
        button->click();
        QVERIFY(chooserSeen);
        const QString endpoint = QStringLiteral("/dataset/export");
        if (cancel) {
            QCOMPARE(server.requests.value(endpoint), 0);
            QVERIFY(!QFile::exists(path));
            return;
        }
        QTRY_COMPARE(server.requests.value(endpoint), 1);
        if (serverError) {
            QTRY_VERIFY(warningSeen);
        } else {
            QTRY_VERIFY(server.pendingExport);
            QVERIFY(!button->isEnabled());
            settings->reject();
            settings = openSettings(window);
            QVERIFY(settings);
            button = settings->findChild<QPushButton *>(QStringLiteral("exportDatasetButton"));
            QVERIFY(button && !button->isEnabled());
            server.completeExport();
            QTRY_VERIFY(QFile::exists(path));
            auto *result = settings->findChild<QLabel *>(QStringLiteral("datasetMessage"));
            QVERIFY(result && result->text().contains(QDir::toNativeSeparators(path)));
        }
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        if (serverError)
            QCOMPARE(file.readAll(), original);
        else
            QCOMPARE(QJsonDocument::fromJson(file.readAll()).object(), server.exportedDataset());
        QVERIFY(button->isEnabled());
    }

    void rejectedImportReportsServerErrorAndAllowsRetry()
    {
        WarehouseServer server;
        server.rejectImport = true;
        QVERIFY2(server.listen(QHostAddress::LocalHost), qPrintable(server.errorString()));
        AppConfig config;
        config.setBaseUrl(server.url());
        ApiClient api(&config);
        WarehouseService warehouse(&api);
        QSignalSpy failure(&warehouse, &WarehouseService::datasetImportFailed);
        QSignalSpy success(&warehouse, &WarehouseService::datasetImported);

        warehouse.importDataset("{}", "application/json");
        QTRY_COMPARE(failure.count(), 1);
        QVERIFY(failure.first().first().toString().contains(QStringLiteral("Неизвестный SKU")));
        QCOMPARE(success.count(), 0);

        server.rejectImport = false;
        warehouse.importDataset("{}", "application/json");
        QTRY_COMPARE(success.count(), 1);
        QCOMPARE(success.first().at(3).toInt(), 12);
        QCOMPARE(failure.count(), 1);
        QCOMPARE(server.requests.value(QStringLiteral("/dataset/import")), 2);
    }

    void switchingServerDiscardsDelayedPreviousSnapshot()
    {
        WarehouseServer previous;
        previous.holdState = true;
        WarehouseServer current;
        current.quantity = 12;
        current.taskSku = QStringLiteral("NEW");
        QVERIFY2(previous.listen(QHostAddress::LocalHost), qPrintable(previous.errorString()));
        QVERIFY2(current.listen(QHostAddress::LocalHost), qPrintable(current.errorString()));
        AppConfig config;
        config.setBaseUrl(previous.url());
        config.save();
        MainWindow window;
        MainController controller(&config, &window);
        controller.start();

        auto *tasks = window.findChild<QTableView *>(QStringLiteral("TasksTable"));
        auto *products = window.findChild<QTableView *>(QStringLiteral("ProductsTable"));
        QVERIFY(tasks);
        QVERIFY(products);
        QTRY_VERIFY(previous.pendingState);
        QTRY_COMPARE(tasks->model()->rowCount(), 1);

        config.setBaseUrl(current.url());
        config.save();
        QCOMPARE(tasks->model()->rowCount(), 0);
        QCOMPARE(products->model()->rowCount(), 0);
        QTRY_COMPARE(tasks->model()->rowCount(), 1);
        QTRY_COMPARE(products->model()->index(0, 3).data().toString(), QStringLiteral("12 шт."));

        QSignalSpy oldResponseClosed(previous.pendingState.data(), &QTcpSocket::disconnected);
        previous.replyState(previous.pendingState);
        if (oldResponseClosed.isEmpty())
            QVERIFY(oldResponseClosed.wait());
        QTest::qWait(100);
        QCOMPARE(products->model()->index(0, 3).data().toString(), QStringLiteral("12 шт."));
    }

    void connectionStatusLivesInHomeHeading()
    {
        AppConfig config;
        MainWindow window;
        MainController controller(&config, &window);
        auto *home = window.findChild<HomePage *>();
        auto *api = controller.findChild<ApiClient *>();
        auto *bar = window.findChild<QWidget *>("TopBar");
        QVERIFY(home && api && bar);

        auto *header = home->findChild<QLayout *>("headerLayout");
        auto *badge = home->findChild<QFrame *>("StatusBanner");
        auto *refresh = bar->findChild<QPushButton *>("refreshPageButton");
        QVERIFY(header && badge && refresh);
        QVERIFY(header->indexOf(badge) >= 0);
        QVERIFY(!bar->findChild<QWidget *>("ConnectionPill"));
        QCOMPARE(window.findChildren<QFrame *>("StatusBanner").size(), 1);
        auto *title = badge->findChild<QLabel *>("StatusTitle");
        QVERIFY(title);

        window.resize(760, 480);
        window.show();
        QCOMPARE(title->text(), connectionStatusText(ConnectionStatus::Checking));
        QStringList hints;
        for (const auto state : {ConnectionStatus::Online, ConnectionStatus::Offline, ConnectionStatus::Checking}) {
            api->connectionStateChanged(state);
            QApplication::processEvents();
            QCOMPARE(title->text(), connectionStatusText(state));
            QCOMPARE(badge->property("state").toString(), connectionStatusProperty(state));
            QVERIFY(badge->accessibleName().contains(title->text()));
            QVERIFY(!badge->toolTip().isEmpty());
            QVERIFY(!hints.contains(badge->toolTip()));
            hints.append(badge->toolTip());

            QVERIFY(title->width() >= title->sizeHint().width());
            const auto *hit = window.childAt(title->mapTo(&window, title->rect().center()));
            QVERIFY(hit && (hit == badge || badge->isAncestorOf(hit)));
        }
        window.setCurrentPage(1);
        QVERIFY(!badge->isVisible());
        QVERIFY(refresh->isVisible() && refresh->isEnabled());
        QCOMPARE(window.childAt(refresh->mapTo(&window, refresh->rect().center())), static_cast<QWidget *>(refresh));
    }

    void refreshTargetsActivePage_data()
    {
        QTest::addColumn<int>("pageIndex");
        QTest::addColumn<QStringList>("refreshed");
        QTest::newRow("products") << 1 << QStringList{"/state", "/products"};
        QTest::newRow("map") << 2 << QStringList{"/state"};
        QTest::newRow("tasks") << 3 << QStringList{"/tasks"};
        QTest::newRow("journal") << 4 << QStringList{"/log"};
    }

    void refreshTargetsActivePage()
    {
        QFETCH(int, pageIndex);
        QFETCH(QStringList, refreshed);
        WarehouseServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        controller.start();
        const auto *products = window.findChild<QTableView *>(QStringLiteral("ProductsTable"));
        QVERIFY(products);
        QTRY_COMPARE(products->model()->rowCount(), 1);
        QTRY_COMPARE(server.requests.size(), 5);
        auto *bar = window.findChild<QWidget *>(QStringLiteral("TopBar"));
        QVERIFY(bar);
        auto *button = bar->findChild<QPushButton *>(QStringLiteral("refreshPageButton"));
        QVERIFY(button);
        window.setCurrentPage(pageIndex);
        QVERIFY(button->isVisible());
        button->click();
        for (const QString &path : refreshed)
            QTRY_COMPARE(server.requests.value(path), 2);
        for (const auto &path : {"/state", "/products", "/tasks", "/log"})
            QCOMPARE(server.requests.value(path), refreshed.contains(path) ? 2 : 1);
    }

    void reducedMotionSettingIsSavedOnlyOnAccept()
    {
        AppConfig config;
        auto &theme = Theme::instance();
        const bool original = theme.reducedMotion();
        for (bool save : {false, true}) {
            SettingsDialog dialog(&config);
            auto *check = dialog.findChild<QCheckBox *>("reducedMotion");
            auto *buttons = dialog.findChild<QDialogButtonBox *>();
            QVERIFY(check && buttons);
            QCOMPARE(check->isChecked(), original);
            check->setChecked(!original);
            buttons->button(save ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
            QCOMPARE(theme.reducedMotion(), save ? !original : original);
        }
        QCOMPARE(QSettings().value("ui/reducedMotion").toBool(), !original);
        SettingsDialog reopened(&config);
        QCOMPARE(reopened.findChild<QCheckBox *>("reducedMotion")->isChecked(), !original);
        theme.setReducedMotion(original);
    }

    void motionKeepsWarehouseContext()
    {
        WarehouseServer server;
        server.productCount = 40;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        MainWindow window;
        MainController controller(&config, &window);
        window.resize(1280, 800);
        window.show();
        controller.start();

        auto *productsPage = window.findChild<ProductsPage *>();
        auto *products = window.findChild<QTableView *>("ProductsTable");
        auto *address = window.findChild<QLineEdit *>("addressSearch");
        auto *selectedCell = window.findChild<QLabel *>("CellCode");
        auto *search = window.findChild<QLineEdit *>("GlobalSearch");
        auto *theme = window.findChild<QPushButton *>("ThemeButton");
        auto *refresh = window.findChild<QPushButton *>("refreshPageButton");
        auto *pages = window.findChild<QStackedWidget *>("Content");
        QVERIFY(productsPage && products && address && selectedCell && search && theme && refresh && pages);
        QTRY_COMPARE(products->model()->rowCount(), 40);
        QTRY_COMPARE(server.requests.size(), 5);
        const auto initialRequests = server.requests;
        window.setCurrentPage(1);
        products->sortByColumn(1, Qt::DescendingOrder);
        QVERIFY(productsPage->selectProductBySku("SKU-12"));
        window.setCurrentPage(2);
        address->setText("A-1-1");
        QTest::keyClick(address, Qt::Key_Return);
        QTRY_COMPARE(selectedCell->text(), QStringLiteral("A-1-1"));

        search->setFocus();
        QTest::keyClicks(search, "SKU");
        window.resize(760, 480);
        theme->click();
        window.resize(1280, 800);
        theme->click();
        QTest::keyClicks(search, "-12");
        auto *overlay = window.findChild<QWidget *>("ThemeTransition");
        QVERIFY(overlay);
        QTRY_VERIFY(!overlay->isVisible());
        QCOMPARE(window.focusWidget(), static_cast<QWidget *>(search));
        QCOMPARE(search->text(), QStringLiteral("SKU-12"));
        QCOMPARE(pages->currentIndex(), 2);
        QCOMPARE(selectedCell->text(), QStringLiteral("A-1-1"));
        QVERIFY(refresh->isVisible() && refresh->isEnabled());
        window.setCurrentPage(1);
        QCOMPARE(productsPage->selectedProductSku(), QStringLiteral("SKU-12"));
        QCOMPARE(products->horizontalHeader()->sortIndicatorSection(), 1);
        QCOMPARE(products->horizontalHeader()->sortIndicatorOrder(), Qt::DescendingOrder);
        for (const auto &path : {"/state", "/products", "/tasks", "/log"})
            QCOMPARE(server.requests.value(path), initialRequests.value(path));
    }

    void refreshesExternalStockAndFindsLabelNameOnMap()
    {
        WarehouseServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        controller.start();

        auto *products = window.findChild<QTableView *>("ProductsTable");
        QTRY_VERIFY(products->model()->rowCount() > 0);
        auto *catalogSearch = window.findChild<QLineEdit *>("ProductSearch");
        catalogSearch->setText(QStringLiteral("Этикетка 0"));
        QTRY_COMPARE(products->model()->rowCount(), 1);
        QCOMPARE(products->model()->index(0, 1).data().toString(), QStringLiteral("Товар 0"));

        window.setCurrentPage(2);
        auto *search = window.findChild<QLineEdit *>("addressSearch");
        auto *locations = window.findChild<QComboBox *>("productLocations");
        auto *label = window.findChild<QLabel *>("CellCode");
        search->setText(QStringLiteral("этикетка 0"));
        QTest::keyClick(search, Qt::Key_Return);
        QTRY_COMPARE(label->text(), QStringLiteral("A-1-1"));
        QVERIFY(locations->currentText().contains(QStringLiteral("Товар 0")));
        const auto initial = server.requests;
        server.quantity = 3;
        QTRY_COMPARE_WITH_TIMEOUT(window.findChild<QLabel *>("totalValue")->text(), QStringLiteral("3"), 6500);
        QCOMPARE(label->text(), QStringLiteral("A-1-1"));
        QCOMPARE(locations->currentData().toString(), label->text());
        QCOMPARE(search->text(), QStringLiteral("этикетка 0"));
        QVERIFY(locations->currentText().contains("3"));
        for (const auto &path : {"/products", "/tasks", "/log"})
            QCOMPARE(server.requests.value(path), initial.value(path));
    }

    void mixedCellKeepsChosenSkuAndFreshTotals()
    {
        WarehouseServer server;
        server.productCount = 2;
        server.secondQuantity = 2;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        controller.start();
        window.setCurrentPage(2);
        auto *map = window.findChild<MapPage *>();
        auto *search = map->findChild<QLineEdit *>("addressSearch");
        auto *locations = map->findChild<QComboBox *>("productLocations");
        auto *pick = map->findChild<QPushButton *>("pickButton");
        auto *move = map->findChild<QPushButton *>("moveButton");
        auto *refresh = window.findChild<QPushButton *>("refreshPageButton");
        auto *products = controller.findChild<ProductTableModel *>();
        QTRY_COMPARE(products->rowCount(), 2);
        QTRY_COMPARE(products->productAt(1).total, 2);
        search->setText("A-1-1");
        QTest::keyClick(search, Qt::Key_Return);
        QVERIFY(!pick->isEnabled() && !move->isEnabled());
        for (const QString &query : QStringList{"SKU-1", "2000000000022", "Товар 1", "Этикетка 1"}) {
            search->setText(query);
            QTest::keyClick(search, Qt::Key_Return);
            QCOMPARE(map->selectedSku(), QStringLiteral("SKU-1"));
            QVERIFY(locations->currentText().contains("SKU-1"));
        }
        search->setText("SKU-");
        QTest::keyClick(search, Qt::Key_Return);
        QCOMPARE(locations->count(), 2);
        locations->setCurrentIndex(1);
        emit locations->activated(1);
        server.secondQuantity = 3;
        refresh->click();
        QTRY_COMPARE(products->productAt(1).total, 3);
        QCOMPARE(locations->currentIndex(), 1);
        for (auto *button : {pick, move}) {
            QString sku, text;
            QTimer::singleShot(0, &window, [&] {
                auto *dialog = qobject_cast<TaskDialog *>(QApplication::activeModalWidget());
                if (!dialog)
                    return;
                auto *combo = dialog->findChild<QComboBox *>("product");
                sku = combo->currentData().toString();
                text = combo->currentText();
                dialog->reject();
            });
            QVERIFY(button->isEnabled());
            button->click();
            QCOMPARE(sku, QStringLiteral("SKU-1"));
            QVERIFY(text.contains("всего 3"));
        }
        server.secondQuantity = 0;
        refresh->click();
        QTRY_COMPARE(locations->count(), 1);
        QCOMPARE(locations->currentIndex(), -1);
        QVERIFY(!pick->isEnabled() && !move->isEnabled());
    }

    void retriesMissingCatalogAndReplacesExternalDataset()
    {
        WarehouseServer server;
        server.rejectCatalog = true;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        controller.start();
        window.setCurrentPage(2);
        auto *products = controller.findChild<ProductTableModel *>();
        auto *api = controller.findChild<ApiClient *>();
        QTRY_COMPARE(server.requests.value("/products"), 1);
        QTRY_COMPARE(api->warehouseToken(), QStringLiteral("demo"));
        server.rejectCatalog = false;
        QTRY_COMPARE_WITH_TIMEOUT(products->rowCount(), 1, 7000);
        server.warehouseToken = "new";
        server.productCount = 2;
        server.taskUid = QString(32, 'b');
        window.findChild<QPushButton *>("refreshPageButton")->click();
        QTRY_COMPARE(products->rowCount(), 2);
        QCOMPARE(api->warehouseToken(), QStringLiteral("new"));
        QTRY_COMPARE(controller.findChild<TaskTableModel *>()->taskAt(0).uid, server.taskUid);
    }

    void snapshotTagsAndTaskIdentity()
    {
        WarehouseServer server;
        server.useTags = true;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        ApiClient api(&config);
        WarehouseService warehouse(&api);
        TaskService tasks(&api);
        QSignalSpy checked(&warehouse, &WarehouseService::stateChecked);
        QSignalSpy failed(&tasks, &TaskService::operationFailed);
        QSignalSpy taskErrors(&tasks, &TaskService::requestFailed);
        QSignalSpy stateErrors(&warehouse, &WarehouseService::requestFailed);
        int loaded = 0;
        Task original;
        connect(&tasks, &TaskService::tasksLoaded, this, [&](const QList<Task> &items) {
            ++loaded;
            original = items.value(0);
        });
        warehouse.loadState();
        tasks.loadTasks();
        QTRY_COMPARE(checked.count(), 1);
        QTRY_COMPARE(loaded, 1);
        warehouse.loadState();
        tasks.loadTasks();
        QTRY_COMPARE(checked.count(), 2);
        QTRY_COMPARE(server.requests.value("/tasks"), 2);
        QVERIFY(server.lastHeaders["/state"].contains("if-none-match: w/\"test\""));
        QVERIFY(server.lastHeaders["/tasks"].contains("if-none-match: w/\"test\""));
        QCOMPARE(loaded, 1);
        QCOMPARE(stateErrors.count() + taskErrors.count(), 0);
        tasks.createTask({TaskType::Place, "SKU-0", {}, {}, "A-1-1", 1});
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(server.lastHeaders["/tasks"].contains("x-warehouse-token: demo"));
        server.taskUid = QString(32, 'b');
        tasks.cancelTask(original);
        QTRY_COMPARE(failed.count(), 2);
        tasks.confirmTask(original, {}, 1);
        tasks.deleteTask(original);
        for (const auto *path : {"/tasks/1/cancel", "/tasks/1/confirm", "/tasks/1"}) {
            QTRY_VERIFY(server.lastHeaders.value(path).contains("x-task-uid: " + original.uid.toLatin1()));
        }
    }

    void staleTaskInvalidatesWarehouseAndDiscardsOldSelection()
    {
        WarehouseServer server;
        server.rejectStale = true;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        AppConfig config;
        config.setBaseUrl(server.url());
        ApiClient api(&config);
        TaskService tasks(&api);
        QVERIFY(api.acceptWarehouse(server.warehouseToken));
        QSignalSpy changed(&api, &ApiClient::warehouseChanged);
        QSignalSpy cancelled(&tasks, &TaskService::taskCancelled);
        Task original;
        original.id = "1";
        original.uid = server.taskUid;
        tasks.cancelTask(original);
        QTRY_COMPARE(changed.count(), 1);
        QVERIFY(api.warehouseToken().isEmpty());
        QCOMPARE(cancelled.count(), 0);
    }

    void showsPlanAndActualAndRejectsOverflow()
    {
        const Task done = JsonCodec::taskFromJson({{"id", 1}, {"status", "done"},
            {"planned_qty", 8}, {"actual_qty", 5}, {"qty", 5}});
        TaskTableModel model;
        model.setTasks({done});
        QCOMPARE(model.index(0, 5).data().toString().trimmed(), QStringLiteral("План 8 · факт 5"));
        bool ok = true;
        QString error;
        JsonCodec::stateFromPayload(R"({"cells":[{"address":"A-1-1","total":2147483648}]})", &ok, &error);
        QVERIFY(!ok && !error.isEmpty());
    }

    void availableCapacityIncludesPendingReservations()
    {
        QJsonObject cell{{"capacity", 50}, {"total", 7}, {"reserved", 40}};
        QCOMPARE(JsonCodec::cellFromJson(cell).freeCapacity(), 3);
        cell.remove("reserved");
        QCOMPARE(JsonCodec::cellFromJson(cell).freeCapacity(), 43);
    }

    void manualRefreshUpdatesAfterConfirmation()
    {
        WarehouseServer server;
        QVERIFY2(server.listen(QHostAddress::LocalHost), qPrintable(server.errorString()));
        AppConfig config;
        config.setBaseUrl(server.url());
        config.save();
        MainWindow window;
        MainController controller(&config, &window);
        window.show();
        controller.start();

        auto *products = window.findChild<QTableView *>(QStringLiteral("ProductsTable"));
        auto *refresh = window.findChild<QPushButton *>(QStringLiteral("refreshPageButton"));
        auto *tasks = controller.findChild<TaskService *>();
        QVERIFY(products);
        QVERIFY(refresh);
        QVERIFY(tasks);
        QTRY_COMPARE(products->model()->index(0, 3).data().toString(), QStringLiteral("7 шт."));
        QTRY_COMPARE(server.requests.size(), 5);
        server.holdState = true;
        refresh->click();
        QTRY_VERIFY(server.pendingState);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/log")), 2);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/products")), 2);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/tasks")), 2);
        QCOMPARE(server.requests.value(QStringLiteral("/state")), 2);

        Task original;
        original.id = "1";
        original.uid = server.taskUid;
        tasks->confirmTask(original, {}, 1);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/tasks/1/confirm")), 1);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/tasks")), 3);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/log")), 3);
        QCOMPARE(server.requests.value(QStringLiteral("/state")), 2);
        QCOMPARE(server.requests.value(QStringLiteral("/products")), 2);

        server.holdState = false;
        server.replyState(server.pendingState, 7);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/state")), 3);
        QTRY_COMPARE(products->model()->index(0, 3).data().toString(), QStringLiteral("6 шт."));
    }

private:
    QTemporaryDir m_settings;
};

QTEST_MAIN(OperatorWorkflowTest)
#include "operatorworkflowtest.moc"
