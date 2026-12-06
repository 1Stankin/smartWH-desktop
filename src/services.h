#pragma once

#include "types.h"

#include <QObject>
#include <QSet>
#include <optional>

class ApiClient;

enum class RefreshMode { Normal, AfterMutation };

class WarehouseService : public QObject
{
    Q_OBJECT

public:
    explicit WarehouseService(ApiClient *api, QObject *parent = nullptr);

    void loadState(RefreshMode mode = RefreshMode::Normal);
    void loadProducts();
    void exportDataset(const QString &path);
    void importDataset(const QByteArray &body, const QByteArray &contentType);

signals:
    void stateChecked();
    void stateLoaded(const WarehouseMap &map);
    void productsLoaded(const QList<Product> &products);
    void datasetExported(const QString &path);
    void datasetExportFailed(const QString &message);
    void datasetImported(int cells, int products, int stockRows, int units);
    void datasetImportFailed(const QString &message);
    void requestFailed(const QString &title, const QString &message);

private:
    void loadProductsPage(quint64 generation, int offset);
    ApiClient *m_api = nullptr;
    std::optional<quint64> m_stateLoading;
    bool m_stateRefreshPending = false;
    std::optional<quint64> m_productsLoading;
    QList<Product> m_products;
    QSet<QString> m_productSkus;
};

class TaskService : public QObject
{
    Q_OBJECT

public:
    explicit TaskService(ApiClient *api, QObject *parent = nullptr);

    void loadTasks(RefreshMode mode = RefreshMode::Normal);
    void createTask(const TaskDraft &draft);
    void confirmTask(const Task &task, const QString &scannedCode, int actualQuantity);
    void cancelTask(const Task &task);
    void deleteTask(const Task &task);

signals:
    void tasksLoaded(const QList<Task> &tasks);
    void taskCreated(const Task &task);
    void taskConfirmed(const QString &taskId, int moved, bool alreadyDone,
                       const QString &message);
    void taskDeleted(const QString &taskId, bool already);
    void taskCancelled(const QString &taskId, bool already, const QString &message);
    void requestFailed(const QString &title, const QString &message);
    void operationFailed(const QString &title, const QString &message);

private:
    ApiClient *m_api = nullptr;
    std::optional<quint64> m_tasksLoading;
    bool m_tasksRefreshPending = false;
};

class LogService : public QObject
{
    Q_OBJECT

public:
    explicit LogService(ApiClient *api, QObject *parent = nullptr);

    void loadLog(RefreshMode mode = RefreshMode::Normal);

signals:
    void logLoaded(const QList<LogEntry> &entries);
    void requestFailed(const QString &title, const QString &message);

private:
    ApiClient *m_api = nullptr;
    std::optional<quint64> m_logLoading;
    bool m_logRefreshPending = false;
    quint64 m_sessionRevision = 0;
};
