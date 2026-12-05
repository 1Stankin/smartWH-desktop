#include "apiclient.h"
#include "appconfig.h"
#include "dialogs.h"
#include "maincontroller.h"
#include "mainwindow.h"
#include "mappage.h"
#include "models.h"
#include "services.h"
#include "theme.h"

#include <QApplication>
#include <QComboBox>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QLabel>
#include <QDir>
#include <QListView>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableView>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrlQuery>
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
                if (url.path() == QStringLiteral("/health")) {
                    reply(socket, QJsonObject{{"ok", true}, {"service", "wms"}});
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
                    const int offset = QUrlQuery(url).queryItemValue(QStringLiteral("offset")).toInt();
                    offsets.append(offset);
                    QJsonArray rows;
                    for (int i = offset; i < qMin(productCount, offset + 500); ++i) {
                        rows.append(QJsonObject{{"sku", QStringLiteral("SKU-%1").arg(i)},
                                                {"name", QStringLiteral("Товар %1").arg(i)},
                                                {"category", i == 500 ? "Редкая категория" : "Основная"},
                                                {"unit", "шт."}, {"total", 99}});
                    }
                    reply(socket, QJsonObject{{"count", productCount}, {"products", rows}});
                } else if (url.path() == QStringLiteral("/tasks")) {
                    QJsonArray tasks;
                    if (taskVisible)
                        tasks.append(QJsonObject{{"id", 1}, {"status", taskStatus}, {"sku", taskSku}, {"qty", 1}});
                    reply(socket, QJsonObject{{"tasks", tasks}});
                } else if (request.startsWith("DELETE /tasks/1 ")) {
                    taskVisible = false;
                    QJsonObject result{{"ok", true}, {"deleted", 1}, {"already", alreadyDeleted}};
                    if (!alreadyDeleted)
                        result.insert("status", taskStatus);
                    reply(socket, result);
                } else if (url.path() == QStringLiteral("/tasks/1/confirm")) {
                    --quantity;
                    reply(socket, QJsonObject{{"ok", true}, {"moved", 1}});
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

    void replyState(QTcpSocket *socket) const
    {
        replyState(socket, quantity);
    }

    void replyState(QTcpSocket *socket, int stockQuantity) const
    {
        const QJsonObject stock{{"sku", "SKU-0"}, {"qty", stockQuantity}};
        const QJsonObject cell{{"address", "A-1-1"}, {"zone", "A"}, {"row", 1}, {"col", 1},
                               {"capacity", 50}, {"total", stockQuantity}, {"rows", QJsonArray{stock}}};
        reply(socket, QJsonObject{{"cells", QJsonArray{cell}}});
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

    QPointer<QTcpSocket> pendingExport;
    bool holdExport = false;
    bool rejectExport = false;
    bool rejectImport = false;
    bool holdState = false;
    int quantity = 7;
    int productCount = 1;
    bool taskVisible = true;
    bool alreadyDeleted = false;
    QJsonObject uploadedDataset;
    QString taskStatus = QStringLiteral("new");
    QString taskSku = QStringLiteral("OLD");
    QHash<QString, int> requests;
    QList<int> offsets;
    QPointer<QTcpSocket> pendingState;
    QPointer<QTcpSocket> pendingSuggestion;

private:
    static void reply(QTcpSocket *socket, const QJsonObject &object, const QByteArray &status = "200 OK")
    {
        const QByteArray body = QJsonDocument(object).toJson(QJsonDocument::Compact);
        socket->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nConnection: close\r\n"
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
        QWheelEvent wheel(anchor, widget.mapToGlobal(anchor), {}, QPoint(0, 480),
                          Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&widget, &wheel);
        QVERIFY(labelInk().height() >= overview.height() * 2);
        widget.resetView();
        QCOMPARE(labelInk(), overview);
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

    void refreshIsOnDemandAndUpdatesAfterConfirmation()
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
        const auto initialRequests = server.requests;

        for (int page : {1, 2, 3, 4, 0})
            window.setCurrentPage(page);
        QTest::qWait(11000);
        for (const auto &path : {"/state", "/products", "/tasks", "/log"})
            QCOMPARE(server.requests.value(path), initialRequests.value(path));

        server.holdState = true;
        refresh->click();
        QTRY_VERIFY(server.pendingState);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/log")), 2);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/products")), 2);
        QTRY_COMPARE(server.requests.value(QStringLiteral("/tasks")), 2);
        QCOMPARE(server.requests.value(QStringLiteral("/state")), 2);

        tasks->confirmTask(QStringLiteral("1"), {}, 1);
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
