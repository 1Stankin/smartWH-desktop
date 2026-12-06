#include "maincontroller.h"
#include "accountdialog.h"
#include "theme.h"
#include "apiclient.h"
#include "appconfig.h"
#include "datasetfile.h"
#include "dialogs.h"
#include "domain.h"
#include "employeespage.h"
#include "homepage.h"
#include "journalpage.h"
#include "mainwindow.h"
#include "mappage.h"
#include "models.h"
#include "productspage.h"
#include "services.h"
#include "taskspage.h"

#include <QAbstractButton>
#include <QDialog>
#include <QTimer>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QStyle>

#include <algorithm>

MainController::MainController(AppConfig *config, MainWindow *window, QObject *parent)
    : QObject(parent)
    , m_config(config)
    , m_window(window)
{
    m_api = new ApiClient(config, this);
    m_warehouse = new WarehouseService(m_api, this);
    m_tasksService = new TaskService(m_api, this);
    m_logService = new LogService(m_api, this);

    m_productModel = new ProductTableModel(this);
    m_stockModel = new StockTableModel(this);
    m_taskModel = new TaskTableModel(this);
    m_logModel = new LogTableModel(this);
    m_mapModel = new WarehouseMapModel(this);

    buildUi();
    connectSignals();
}

void MainController::start()
{
    m_serverGeneration = m_api->serverGeneration();
    auto *refresh = new QTimer(this);
    connect(refresh, &QTimer::timeout, this, [this] {
        if (!m_window->isVisible() || m_datasetAction == DatasetAction::Importing)
            return;
        m_warehouse->loadState();
        if (!m_productsReady)
            m_warehouse->loadProducts();
        if (m_tasksPage->isVisible() || m_homePage->isVisible())
            m_tasksService->loadTasks();
        if (m_journalPage->isVisible() || m_homePage->isVisible())
            m_logService->loadLog();
    });
    refresh->start(3000);
    m_api->startHealthMonitoring();
    m_homePage->setServerAddress(m_config->baseUrl());
    m_window->showStatusMessage(tr("Подключение к %1").arg(m_config->baseUrl()), 4000);
    loadAll();
}

void MainController::buildUi()
{
    m_homePage = new HomePage(m_logModel);

    m_productsPage = new ProductsPage;
    m_productsPage->setProductsModel(m_productModel);
    m_productsPage->setStockModel(m_stockModel);

    m_mapPage = new MapPage;
    m_mapPage->setMapModel(m_mapModel);

    m_tasksPage = new TasksPage;
    m_tasksPage->setTasksModel(m_taskModel);

    m_journalPage = new JournalPage;
    m_journalPage->setEntriesModel(m_logModel);

    m_window->addPage(tr("Главная"), m_homePage);
    m_window->addPage(tr("Товары"), m_productsPage);
    m_window->addPage(tr("Карта склада"), m_mapPage);
    m_window->addPage(tr("Задания"), m_tasksPage);
    m_window->addPage(tr("Журнал"), m_journalPage);
    m_employeesPage = new EmployeesPage(m_api);
    m_window->addEmployeesPage(m_employeesPage);
}

void MainController::connectSignals()
{
    connect(m_api, &ApiClient::warehouseChanged, this, [this] {
        m_serverGeneration = m_api->serverGeneration();
        clearWarehouse();
        setDatasetAction(DatasetAction::Idle);
        loadAll();
        m_window->showStatusMessage(tr("Склад или задание изменились. Проверьте данные и выберите задание заново."), 9000);
    });
    connect(m_api, &ApiClient::sessionExpired, this, [this] {
        m_window->showStatusMessage(tr("Сеанс истёк. Войдите снова для работы от своего имени."), 10000);
    });
    connect(m_warehouse, &WarehouseService::stateChecked, this, [this] {
        m_lastStateCheck = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
        m_window->setDataFreshness(tr("Остатки · %1").arg(m_lastStateCheck));
    });
    connect(m_api, &ApiClient::connectionStateChanged, m_homePage, &HomePage::setConnectionState);
    connect(m_employeesPage, &EmployeesPage::accountRequested, this, [this] {
        auto *dialog = new AccountDialog(m_api, m_window);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->open();
    });
    connect(m_window, &MainWindow::settingsRequested,
            this, &MainController::openSettings);
    connect(m_window, &MainWindow::globalSearchRequested, this, [this](const QString &query) {
        m_window->setCurrentPage(1);
        m_productsPage->setSearchQuery(query);
    });
    connect(m_window, &MainWindow::refreshRequested, this, [this](QWidget *page) {
        if (page == m_homePage) {
            loadAll();
        } else if (page == m_productsPage) {
            m_warehouse->loadState();
            m_warehouse->loadProducts();
        } else if (page == m_mapPage) {
            m_warehouse->loadState();
            if (!m_productsReady)
                m_warehouse->loadProducts();
        } else if (page == m_tasksPage) {
            m_tasksService->loadTasks();
        } else if (page == m_journalPage) {
            m_logService->loadLog();
        } else if (page == m_employeesPage) {
            m_employeesPage->refresh();
        }
    });
    connect(m_warehouse, &WarehouseService::datasetImported, this,
            [this](int cells, int products, int stockRows, int units) {
                m_api->invalidateWarehouseRequests();
                m_serverGeneration = m_api->serverGeneration();
                clearWarehouse();
                loadAll();
                setDatasetAction(DatasetAction::Idle, tr("Датасет загружен. Ячеек: %1, товаров: %2, строк остатков: %3, единиц: %4.")
                                     .arg(cells).arg(products).arg(stockRows).arg(units));
            });
    connect(m_warehouse, &WarehouseService::datasetImportFailed, this, [this](const QString &message) {
        setDatasetAction(DatasetAction::Idle);
        showOperationError(tr("Ошибка загрузки датасета"), message);
    });
    connect(m_warehouse, &WarehouseService::datasetExported, this, [this](const QString &path) {
        setDatasetAction(DatasetAction::Idle, tr("Датасет сохранён в %1").arg(QDir::toNativeSeparators(path)));
    });
    connect(m_warehouse, &WarehouseService::datasetExportFailed, this, [this](const QString &message) {
        setDatasetAction(DatasetAction::Idle);
        showOperationError(tr("Ошибка выгрузки датасета"), message);
    });
    connect(m_homePage, &HomePage::productsRequested, this, [this] {
        m_window->setCurrentPage(1);
    });
    connect(m_homePage, &HomePage::mapRequested, this, [this] {
        m_window->setCurrentPage(2);
    });
    connect(m_homePage, &HomePage::tasksRequested, this, [this] {
        m_window->setCurrentPage(3);
    });
    connect(m_homePage, &HomePage::journalRequested, this, [this] {
        m_window->setCurrentPage(4);
    });

    connect(m_productsPage, &ProductsPage::searchChanged,
            this, &MainController::applyProductFilter);
    connect(m_productsPage, &ProductsPage::productSelectionChanged, this,
            [this](const QString &sku) {
                if (sku != m_selectedProductSku) {
                    m_selectedProductSku = sku;
                    m_selectedStockAddress.clear();
                    m_productsPage->clearStockSelection();
                }
                updateStockForProduct(sku);
            });
    connect(m_productsPage, &ProductsPage::stockSelectionChanged, this,
            [this](const QString &address) {
                m_selectedStockAddress = address;
            });
    connect(m_productsPage, &ProductsPage::placeRequested, this, [this] {
        TaskDraft preset;
        preset.type = TaskType::Place;
        preset.sku = m_selectedProductSku;
        openTaskDialog(preset);
    });
    connect(m_productsPage, &ProductsPage::pickRequested, this, [this] {
        if (m_selectedProductSku.isEmpty() || m_selectedStockAddress.isEmpty())
            return;
        const QHash<QString, int> available = availabilityForAddress(m_selectedStockAddress);
        if (available.value(m_selectedProductSku, 0) <= 0)
            return;
        TaskDraft preset;
        preset.type = TaskType::Pick;
        preset.sku = m_selectedProductSku;
        preset.fromAddress = m_selectedStockAddress;
        openTaskDialog(preset, available);
    });
    connect(m_productsPage, &ProductsPage::moveRequested, this, [this] {
        if (m_selectedProductSku.isEmpty() || m_selectedStockAddress.isEmpty())
            return;
        const QHash<QString, int> available = availabilityForAddress(m_selectedStockAddress);
        if (available.value(m_selectedProductSku, 0) <= 0)
            return;
        TaskDraft preset;
        preset.type = TaskType::Move;
        preset.sku = m_selectedProductSku;
        preset.fromAddress = m_selectedStockAddress;
        openTaskDialog(preset, available);
    });

    connect(m_mapPage, &MapPage::cellSelected, this, [this](const QString &address) {
        m_selectedCell = m_mapModel->cellByAddress(address);
        m_mapPage->setSelectedCell(m_selectedCell);
    });
    connect(m_mapPage, &MapPage::placeRequested, this, [this] {
        if (!m_selectedCell.isValid())
            return;
        TaskDraft preset;
        preset.type = TaskType::Place;
        preset.sku = m_mapPage->selectedSku().isEmpty() ? m_selectedProductSku : m_mapPage->selectedSku();
        preset.toAddress = m_selectedCell.address;
        openTaskDialog(preset);
    });
    auto openFromMap = [this](TaskType type) {
        const QString sku = m_mapPage->selectedSku();
        const auto available = availabilityForAddress(m_selectedCell.address);
        if (sku.isEmpty() || available.value(sku) <= 0)
            return;
        TaskDraft preset;
        preset.type = type;
        preset.sku = sku;
        preset.fromAddress = m_selectedCell.address;
        openTaskDialog(preset, available);
    };
    connect(m_mapPage, &MapPage::pickRequested, this, [openFromMap] { openFromMap(TaskType::Pick); });
    connect(m_mapPage, &MapPage::moveRequested, this, [openFromMap] { openFromMap(TaskType::Move); });

    connect(m_tasksPage, &TasksPage::filterChanged, this, [this](const QString &key) {
        m_taskFilter = key;
        applyTaskFilter();
    });
    connect(m_tasksPage, &TasksPage::confirmRequested,
            this, &MainController::openConfirmDialog);
    connect(m_tasksPage, &TasksPage::deleteRequested,
            this, &MainController::deleteTask);
    connect(m_tasksPage, &TasksPage::cancelRequested,
            this, &MainController::cancelTask);

    connect(m_warehouse, &WarehouseService::stateLoaded, this, [this](const WarehouseMap &map) {
        m_stateReady = true;
        m_stockTotals.clear();
        m_mapModel->setMap(map);
        m_mapPage->setSummary(map.cellCount(), map.occupiedCount());
        m_cellCount = map.cellCount();
        m_occupiedCount = map.occupiedCount();
        m_stockUnits = 0;
        m_stockCapacity = 0;
        for (const WarehouseZone &zone : map.zones) {
            for (const WarehouseCell &cell : zone.cells) {
                m_stockUnits += cell.total;
                m_stockCapacity += cell.capacity;
                for (const CellStock &stock : cell.rows)
                    m_stockTotals[stock.sku] += stock.quantity;
            }
        }
        updateHomeMetrics();

        if (!m_selectedCell.address.isEmpty()) {
            const WarehouseCell updated = map.cellByAddress(m_selectedCell.address);
            m_selectedCell = updated;
            if (updated.isValid())
                m_mapPage->setSelectedCell(updated);
            else
                m_mapPage->clearSelection();
        }

        m_productModel->setStockTotals(m_stockTotals);
        updateStockForProduct(m_selectedProductSku);
    });
    connect(m_warehouse, &WarehouseService::productsLoaded, this,
            [this](const QList<Product> &products) {
                m_productsReady = true;
                m_allProducts = products;
                m_mapPage->setCatalog(products);
                m_productCount = products.size();
                updateHomeMetrics();
                applyProductFilter(m_productsPage->searchQuery());
            });

    connect(m_tasksService, &TaskService::tasksLoaded, this,
            [this](const QList<Task> &tasks) {
                m_allTasks = tasks;
                m_newTaskCount = 0;
                for (const Task &task : tasks) {
                    if (task.status == TaskStatus::New)
                        ++m_newTaskCount;
                }
                updateHomeMetrics();
                applyTaskFilter();
            });
    connect(m_tasksService, &TaskService::taskCreated, this, [this](const Task &task) {
        m_taskToSelect = task.id;
        m_window->showStatusMessage(tr("Задание #%1 создано").arg(task.id), 5000);
        m_tasksService->loadTasks(RefreshMode::AfterMutation);
        m_warehouse->loadState(RefreshMode::AfterMutation);
    });
    connect(m_tasksService, &TaskService::taskConfirmed, this,
            [this](const QString &taskId, int moved, bool alreadyDone, const QString &message) {
                Q_UNUSED(taskId)
                if (alreadyDone) {
                    m_window->showStatusMessage(
                        message.isEmpty() ? tr("Задание уже выполнено") : message, 5000);
                } else {
                    m_window->showStatusMessage(
                        tr("Операция выполнена: %1 ед.").arg(moved), 5000);
                }
                m_tasksService->loadTasks(RefreshMode::AfterMutation);
                m_warehouse->loadState(RefreshMode::AfterMutation);
                m_logService->loadLog(RefreshMode::AfterMutation);
            });
    connect(m_tasksService, &TaskService::taskDeleted, this,
            [this](const QString &taskId, bool already) {
                m_window->showStatusMessage(
                    (already ? tr("Задание #%1 уже удалено") : tr("Задание #%1 удалено"))
                        .arg(taskId), 5000);
                m_tasksService->loadTasks(RefreshMode::AfterMutation);
                m_warehouse->loadState(RefreshMode::AfterMutation);
            });
    connect(m_tasksService, &TaskService::taskCancelled, this,
            [this](const QString &taskId, bool already, const QString &message) {
                Q_UNUSED(taskId)
                if (already) {
                    m_window->showStatusMessage(
                        message.isEmpty() ? tr("Задание уже отменено") : message, 5000);
                } else {
                    m_window->showStatusMessage(tr("Задание отменено"), 5000);
                }
                m_tasksService->loadTasks(RefreshMode::AfterMutation);
                m_warehouse->loadState(RefreshMode::AfterMutation);
            });

    connect(m_logService, &LogService::logLoaded, this,
            [this](const QList<LogEntry> &entries) {
                const QString selected = m_journalPage->selectedEntryId();
                m_logModel->setEntries(entries);
                m_journalPage->selectEntry(selected);
                m_journalPage->setSummary(entries.size());
                m_logCount = entries.size();
                updateHomeMetrics();
            });

    connect(m_warehouse, &WarehouseService::requestFailed,
            this, &MainController::showError);
    connect(m_tasksService, &TaskService::requestFailed,
            this, &MainController::showError);
    connect(m_logService, &LogService::requestFailed,
            this, &MainController::showError);
    connect(m_tasksService, &TaskService::operationFailed, this,
            [this](const QString &title, const QString &message) {
                m_tasksService->loadTasks(RefreshMode::AfterMutation);
                m_warehouse->loadState(RefreshMode::AfterMutation);
                m_logService->loadLog(RefreshMode::AfterMutation);
                showOperationError(title, message);
            });

    connect(m_config, &AppConfig::changed, this, [this] {
        if (m_serverGeneration != m_api->serverGeneration()) {
            m_serverGeneration = m_api->serverGeneration();
            setDatasetAction(DatasetAction::Idle);
            clearWarehouse();
        }
        m_lastError.clear();
        m_lastErrorAt = QDateTime();
        m_homePage->setServerAddress(m_config->baseUrl());
        m_window->showStatusMessage(tr("Настройки сохранены, обновляю данные"), 4000);
        loadAll();
    });
}

void MainController::loadAll()
{
    m_warehouse->loadState();
    m_warehouse->loadProducts();
    m_tasksService->loadTasks();
    m_logService->loadLog();
}

void MainController::clearWarehouse()
{
    m_lastStateCheck.clear();
    m_window->setDataFreshness(tr("Загрузка…"));
    m_stateReady = false;
    m_productsReady = false;
    m_selectedProductSku.clear();
    m_selectedStockAddress.clear();
    m_selectedCell = {};
    m_taskToSelect.clear();
    m_stockTotals.clear();
    m_allProducts.clear();
    m_mapPage->setCatalog({});
    m_allTasks.clear();

    m_productCount = 0;
    m_cellCount = 0;
    m_occupiedCount = 0;
    m_stockUnits = 0;
    m_stockCapacity = 0;
    m_newTaskCount = 0;
    m_logCount = 0;

    m_mapModel->setMap({});
    m_mapPage->clearSelection();
    m_mapPage->setSummary(0, 0);
    applyProductFilter(m_productsPage->searchQuery());
    applyTaskFilter();
    m_logModel->setEntries({});
    m_journalPage->setSummary(0);
    updateHomeMetrics();
}

void MainController::setDatasetAction(DatasetAction action, const QString &message)
{
    m_datasetAction = action;
    if (m_settingsDialog)
        m_settingsDialog->setDatasetAction(action, message);
    if (!message.isEmpty())
        m_window->showStatusMessage(message, 12000);
}

void MainController::selectDataset()
{
    const quint64 generation = m_api->serverGeneration();
    QFileDialog picker(m_settingsDialog, tr("Выберите датасет или один из CSV-файлов набора"));
    picker.setObjectName(QStringLiteral("datasetFileDialog"));
    picker.setFileMode(QFileDialog::ExistingFile);
    picker.setNameFilter(tr("Датасеты (*.json *.zip locations.csv products.csv inventory_initial.csv)"));
    if (picker.exec() != QDialog::Accepted || generation != m_api->serverGeneration())
        return;

    const QString path = picker.selectedFiles().value(0);
    if (path.isEmpty())
        return;
    QString error;
    const auto file = readDatasetFile(path, error);
    if (!file) {
        showOperationError(tr("Ошибка чтения датасета"), error);
        return;
    }

    const QFileInfo selected(path);
    const QString label = selected.suffix().compare(QStringLiteral("csv"), Qt::CaseInsensitive) == 0
        ? QDir::toNativeSeparators(selected.absoluteFilePath()) : selected.fileName();
    QMessageBox confirm(QMessageBox::Question, tr("Загрузка датасета"),
                        tr("Загрузить набор «%1»?").arg(label),
                        QMessageBox::Yes | QMessageBox::Cancel, m_settingsDialog);
    confirm.setObjectName(QStringLiteral("datasetImportConfirmation"));
    confirm.setTextFormat(Qt::PlainText);
    confirm.setInformativeText(tr("На сервере %1 ячейки, товары и остатки будут заменены. "
                                  "Текущие задания и журнал операций будут очищены.").arg(m_config->baseUrl()));
    confirm.setDefaultButton(QMessageBox::Cancel);
    confirm.button(QMessageBox::Yes)->setText(tr("Загрузить"));
    confirm.button(QMessageBox::Cancel)->setText(tr("Отмена"));
    if (confirm.exec() != QMessageBox::Yes || generation != m_api->serverGeneration())
        return;
    setDatasetAction(DatasetAction::Importing);
    m_warehouse->importDataset(file->payload, file->contentType);
}

void MainController::exportDataset()
{
    const quint64 generation = m_api->serverGeneration();
    QFileDialog picker(m_settingsDialog, tr("Сохранить датасет"));
    picker.setObjectName(QStringLiteral("datasetExportDialog"));
    picker.setAcceptMode(QFileDialog::AcceptSave);
    picker.setNameFilter(tr("Датасет JSON (*.json)"));
    picker.setDefaultSuffix(QStringLiteral("json"));
    picker.selectFile(QStringLiteral("smartwh-dataset.json"));
    if (picker.exec() != QDialog::Accepted || generation != m_api->serverGeneration())
        return;

    const QString path = picker.selectedFiles().value(0);
    if (path.isEmpty())
        return;
    setDatasetAction(DatasetAction::Exporting);
    m_warehouse->exportDataset(path);
}

void MainController::applyProductFilter(const QString &query)
{
    const QString keepSku = !m_selectedProductSku.isEmpty()
        ? m_selectedProductSku : m_productsPage->selectedProductSku();
    const QString needle = query.trimmed();
    QList<Product> filtered;
    filtered.reserve(m_allProducts.size());
    for (const Product &product : m_allProducts) {
        if (needle.isEmpty()
            || product.name.contains(needle, Qt::CaseInsensitive)
            || product.sourceName.contains(needle, Qt::CaseInsensitive)
            || product.sku.contains(needle, Qt::CaseInsensitive)
            || product.barcode.contains(needle, Qt::CaseInsensitive)
            || product.category.contains(needle, Qt::CaseInsensitive)) {
            Product visible = product;
            if (m_stateReady)
                visible.total = m_stockTotals.value(product.sku);
            filtered.append(visible);
        }
    }

    m_productModel->setProducts(filtered);
    m_productsPage->setProductCount(filtered.size());

    bool restored = false;
    if (!keepSku.isEmpty())
        restored = m_productsPage->selectProductBySku(keepSku);
    if (!restored && !filtered.isEmpty())
        m_productsPage->selectFirstProduct();
    if (filtered.isEmpty()) {
        m_selectedProductSku.clear();
        m_selectedStockAddress.clear();
        m_stockModel->clear();
        m_productsPage->setProductInfo({}, {}, {});
    }
}

void MainController::applyTaskFilter()
{
    QList<Task> filtered;
    filtered.reserve(m_allTasks.size());
    for (const Task &task : m_allTasks) {
        if (m_taskFilter.isEmpty() || taskStatusKey(task.status) == m_taskFilter)
            filtered.append(task);
    }

    const QString selectedId = m_tasksPage->selectedTaskId();
    m_taskModel->setTasks(filtered);
    m_tasksPage->setTaskCount(filtered.size());
    if (!m_taskToSelect.isEmpty()) {
        m_tasksPage->selectTaskById(m_taskToSelect);
        m_taskToSelect.clear();
    } else if (!selectedId.isEmpty()) {
        m_tasksPage->selectTaskById(selectedId);
    }
    m_tasksPage->refreshActions();
}

void MainController::updateHomeMetrics()
{
    m_homePage->setMetrics(m_productCount, m_cellCount, m_occupiedCount,
                           m_newTaskCount, m_logCount, m_stockUnits, m_stockCapacity);
}

void MainController::updateStockForProduct(const QString &sku)
{
    if (sku.isEmpty()) {
        m_stockModel->clear();
        m_productsPage->setProductInfo({}, {}, {});
        return;
    }

    const int productRow = m_productModel->rowForSku(sku);
    if (productRow < 0)
        return;
    const Product product = m_productModel->productAt(productRow);

    QList<StockRecord> records;
    const WarehouseMap map = m_mapModel->map();
    for (const WarehouseZone &zone : map.zones) {
        for (const WarehouseCell &cell : zone.cells) {
            for (const CellStock &row : cell.rows) {
                if (row.sku == sku) {
                    StockRecord record;
                    record.address = cell.address;
                    record.zone = cell.zone;
                    record.quantity = row.quantity;
                    records.append(record);
                }
            }
        }
    }

    const QString keepAddress = m_selectedStockAddress;
    m_stockModel->setRecords(records);
    if (!keepAddress.isEmpty() && m_productsPage->selectStockAddress(keepAddress)) {
        m_selectedStockAddress = keepAddress;
    } else {
        m_selectedStockAddress.clear();
        m_productsPage->clearStockSelection();
    }

    m_productsPage->setProductInfo(product.name, product.sku, product.barcode,
                                   product.unit, product.category);
    if (m_stateReady)
        m_productsPage->setStockSummary(m_stockTotals.value(sku), records.size(), product.unit);
}

void MainController::openTaskDialog(const TaskDraft &preset,
                                   const QHash<QString, int> &availableAtSource)
{
    if (!m_productsReady || !m_stateReady) {
        m_window->showStatusMessage(tr("Дождитесь загрузки каталога и состояния склада"), 5000);
        return;
    }
    if (m_allProducts.isEmpty()) {
        m_window->showStatusMessage(tr("В каталоге нет товаров"), 5000);
        return;
    }

    const quint64 generation = m_api->serverGeneration();
    auto products = m_allProducts;
    for (Product &product : products)
        product.total = m_stockTotals.value(product.sku);
    TaskDialog dialog(products, availableAtSource, freeCapacityByAddress(), preset, m_window, m_api);
    connect(m_api, &ApiClient::warehouseChanged, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || generation != m_api->serverGeneration())
        return;

    const TaskDraft draft = dialog.draft();
    QString error;
    if (!validateDraft(draft, &error)) {
        QMessageBox::warning(m_window, tr("Новое задание"), error);
        return;
    }

    m_tasksService->createTask(draft);
    m_window->showStatusMessage(tr("Создаю задание…"), 3000);
}

void MainController::cancelTask(const QString &taskId)
{
    const int row = m_taskModel->rowForId(taskId);
    if (row < 0)
        return;
    const Task task = m_taskModel->taskAt(row);
    if (task.status != TaskStatus::New)
        return;

    QMessageBox box(QMessageBox::Question, tr("Отмена задания"),
                    tr("Отменить задание #%1?").arg(task.id),
                    QMessageBox::Yes | QMessageBox::No, m_window);
    box.setDefaultButton(QMessageBox::No);
    box.button(QMessageBox::Yes)->setText(tr("Отменить"));
    box.button(QMessageBox::No)->setText(tr("Оставить"));
    const quint64 generation = m_api->serverGeneration();
    connect(m_api, &ApiClient::warehouseChanged, &box, &QDialog::reject);
    if (box.exec() != QMessageBox::Yes || generation != m_api->serverGeneration())
        return;

    m_tasksService->cancelTask(task);
    m_window->showStatusMessage(tr("Отменяю задание…"), 3000);
}

void MainController::deleteTask(const QString &taskId)
{
    const int row = m_taskModel->rowForId(taskId);
    if (row < 0)
        return;
    const Task task = m_taskModel->taskAt(row);

    QMessageBox box(QMessageBox::Question, tr("Удаление задания"),
                    tr("Удалить задание #%1?").arg(taskId),
                    QMessageBox::Yes | QMessageBox::No, m_window);
    const int iconSize = box.style()->pixelMetric(QStyle::PM_MessageBoxIconSize, nullptr, &box);
    box.setIconPixmap(Theme::instance().deleteIcon().pixmap(iconSize, iconSize));
    box.setInformativeText(tr("Остатки и записи в журнале сохранятся. Восстановить задание нельзя."));
    box.setDefaultButton(QMessageBox::No);
    box.button(QMessageBox::Yes)->setText(tr("Удалить"));
    box.button(QMessageBox::No)->setText(tr("Оставить"));
    const quint64 generation = m_api->serverGeneration();
    connect(m_api, &ApiClient::warehouseChanged, &box, &QDialog::reject);
    if (box.exec() != QMessageBox::Yes || generation != m_api->serverGeneration())
        return;

    m_tasksService->deleteTask(task);
    m_window->showStatusMessage(tr("Удаляю задание…"), 3000);
}

bool MainController::validateDraft(const TaskDraft &draft, QString *error) const
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };

    if (std::none_of(m_allProducts.cbegin(), m_allProducts.cend(), [&draft](const Product &product) {
            return product.sku == draft.sku;
        }))
        return fail(tr("Товар не найден в каталоге."));
    if (draft.quantity <= 0)
        return fail(tr("Количество должно быть положительным."));

    const WarehouseMap map = m_mapModel->map();
    if (taskTypeHasSource(draft.type)) {
        const WarehouseCell source = map.cellByAddress(draft.fromAddress);
        if (!source.isValid())
            return fail(tr("Ячейка %1 не найдена.").arg(draft.fromAddress));

        int available = 0;
        for (const CellStock &row : source.rows) {
            if (row.sku == draft.sku) {
                available = row.quantity;
                break;
            }
        }
        if (available <= 0)
            return fail(tr("В ячейке %1 нет товара %2.").arg(source.address, draft.sku));
        if (draft.quantity > available) {
            return fail(tr("В ячейке %1 доступно только %2.")
                            .arg(source.address)
                            .arg(available));
        }
    }

    if (taskTypeHasTarget(draft.type)) {
        const WarehouseCell target = map.cellByAddress(draft.toAddress);
        if (!target.isValid())
            return fail(tr("Ячейка %1 не найдена.").arg(draft.toAddress));
        if (taskTypeHasSource(draft.type) && draft.fromAddress == draft.toAddress)
            return fail(tr("Адреса источника и назначения должны различаться."));
        if (target.capacity > 0) {
            const int free = target.freeCapacity();
            if (draft.quantity > free) {
                if (free == 0)
                    return fail(tr("Ячейка %1 заполнена.").arg(target.address));
                return fail(tr("В ячейке %1 свободно только %2 ед.")
                                .arg(target.address)
                                .arg(free));
            }
        }
    }

    return true;
}

QHash<QString, int> MainController::availabilityForAddress(const QString &address) const
{
    QHash<QString, int> result;
    const WarehouseCell cell = m_mapModel->cellByAddress(address);
    for (const CellStock &row : cell.rows)
        result.insert(row.sku, row.quantity);
    return result;
}

QHash<QString, int> MainController::freeCapacityByAddress() const
{
    QHash<QString, int> result;
    const WarehouseMap map = m_mapModel->map();
    for (const WarehouseZone &zone : map.zones) {
        for (const WarehouseCell &cell : zone.cells) {
            if (cell.capacity > 0) {
                result.insert(normalizeAddress(cell.address),
                              cell.freeCapacity());
            }
        }
    }
    return result;
}

void MainController::openConfirmDialog(const QString &taskId)
{
    const int row = m_taskModel->rowForId(taskId);
    if (row < 0)
        return;
    const Task task = m_taskModel->taskAt(row);
    if (task.status != TaskStatus::New)
        return;

    const quint64 generation = m_api->serverGeneration();
    ConfirmDialog dialog(task, m_window);
    dialog.setWindowTitle(tr("Подтверждение · %1").arg(m_api->signedIn() ? m_api->accountLogin() : tr("Гость")));
    connect(m_api, &ApiClient::sessionChanged, &dialog, &QDialog::reject);
    connect(m_api, &ApiClient::warehouseChanged, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || generation != m_api->serverGeneration())
        return;
    m_tasksService->confirmTask(task, dialog.scannedCode(), dialog.actualQuantity());
    m_window->showStatusMessage(tr("Подтверждаю задание…"), 3000);
}

void MainController::openSettings()
{
    if (m_settingsDialog && m_settingsDialog->isVisible())
        return;
    auto *dialog = new SettingsDialog(m_config, m_window);
    m_settingsDialog = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setDatasetAction(m_datasetAction);
    connect(dialog, &SettingsDialog::importDatasetRequested, this, &MainController::selectDataset);
    connect(dialog, &SettingsDialog::exportDatasetRequested, this, &MainController::exportDataset);
    dialog->open();
}

void MainController::showError(const QString &title, const QString &message)
{
    m_window->setDataFreshness(m_lastStateCheck.isEmpty()
        ? tr("Нет связи") : tr("Устарели · %1").arg(m_lastStateCheck));
    const QString text = QStringLiteral("%1: %2").arg(title, message);
    const QDateTime now = QDateTime::currentDateTime();
    if (m_lastErrorAt.isValid() && m_lastErrorAt.msecsTo(now) < 8000)
        return;
    m_lastError = text;
    m_lastErrorAt = now;
    m_window->showStatusMessage(text, 10000);
}

void MainController::showOperationError(const QString &title, const QString &message)
{
    m_window->showStatusMessage(QStringLiteral("%1: %2").arg(title, message), 10000);
    QMessageBox::warning(m_settingsDialog && m_settingsDialog->isVisible() ? static_cast<QWidget *>(m_settingsDialog.data()) : m_window, title, message);
}
