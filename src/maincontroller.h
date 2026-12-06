#pragma once

#include "types.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointer>

class ApiClient;
class AppConfig;
class SettingsDialog;
class MainWindow;
class WarehouseService;
class TaskService;
class LogService;
class EmployeesPage;
class HomePage;
class ProductsPage;
class MapPage;
class TasksPage;
class JournalPage;
class ProductTableModel;
class StockTableModel;
class TaskTableModel;
class LogTableModel;
class WarehouseMapModel;

class MainController : public QObject
{
    Q_OBJECT

public:
    explicit MainController(AppConfig *config, MainWindow *window, QObject *parent = nullptr);

    void start();

private:
    void buildUi();
    void connectSignals();
    void loadAll();
    void clearWarehouse();
    void setDatasetAction(DatasetAction action, const QString &message = {});
    void selectDataset();
    void exportDataset();
    void applyProductFilter(const QString &query);
    void applyTaskFilter();
    void updateHomeMetrics();
    void updateStockForProduct(const QString &sku);
    void openTaskDialog(const TaskDraft &preset,
                        const QHash<QString, int> &availableAtSource = {});
    void deleteTask(const QString &taskId);
    void cancelTask(const QString &taskId);
    bool validateDraft(const TaskDraft &draft, QString *error) const;
    QHash<QString, int> availabilityForAddress(const QString &address) const;
    QHash<QString, int> freeCapacityByAddress() const;
    void openConfirmDialog(const QString &taskId);
    void openSettings();
    void showError(const QString &title, const QString &message);
    void showOperationError(const QString &title, const QString &message);

    QPointer<SettingsDialog> m_settingsDialog;
    DatasetAction m_datasetAction = DatasetAction::Idle;
    AppConfig *m_config = nullptr;
    MainWindow *m_window = nullptr;
    ApiClient *m_api = nullptr;
    WarehouseService *m_warehouse = nullptr;
    TaskService *m_tasksService = nullptr;
    LogService *m_logService = nullptr;

    ProductTableModel *m_productModel = nullptr;
    StockTableModel *m_stockModel = nullptr;
    TaskTableModel *m_taskModel = nullptr;
    LogTableModel *m_logModel = nullptr;
    WarehouseMapModel *m_mapModel = nullptr;

    EmployeesPage *m_employeesPage = nullptr;
    HomePage *m_homePage = nullptr;
    ProductsPage *m_productsPage = nullptr;
    MapPage *m_mapPage = nullptr;
    TasksPage *m_tasksPage = nullptr;
    JournalPage *m_journalPage = nullptr;

    QList<Product> m_allProducts;
    QList<Task> m_allTasks;
    QHash<QString, int> m_stockTotals;
    quint64 m_serverGeneration = 0;
    bool m_stateReady = false;
    bool m_productsReady = false;
    int m_productCount = 0;
    int m_cellCount = 0;
    int m_occupiedCount = 0;
    int m_stockUnits = 0;
    int m_stockCapacity = 0;
    int m_newTaskCount = 0;
    int m_logCount = 0;
    QString m_selectedProductSku;
    QString m_selectedStockAddress;
    QString m_taskFilter;
    QString m_taskToSelect;
    WarehouseCell m_selectedCell;
    QString m_lastStateCheck;
    QString m_lastError;
    QDateTime m_lastErrorAt;
};
