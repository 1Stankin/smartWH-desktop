#pragma once

#include "types.h"

#include <QAbstractTableModel>
#include <QHash>
#include <QObject>

class QTableView;

void setSortableTableModel(QTableView *view, QAbstractItemModel *model,
                           int initialColumn = -1, Qt::SortOrder initialOrder = Qt::AscendingOrder);

class ProductTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    explicit ProductTableModel(QObject *parent = nullptr);

    void setProducts(const QList<Product> &products);
    void setStockTotals(const QHash<QString, int> &totals);
    QList<Product> products() const { return m_products; }
    Product productAt(int row) const;
    int rowForSku(const QString &sku) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QList<Product> m_products;
};

class StockTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    explicit StockTableModel(QObject *parent = nullptr);

    void setRecords(const QList<StockRecord> &records);
    void clear();
    QList<StockRecord> records() const { return m_records; }
    StockRecord recordAt(int row) const;
    int rowForAddress(const QString &address) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QList<StockRecord> m_records;
};

class TaskTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    explicit TaskTableModel(QObject *parent = nullptr);

    void setTasks(const QList<Task> &tasks);
    QList<Task> tasks() const { return m_tasks; }
    Task taskAt(int row) const;
    int rowForId(const QString &id) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QList<Task> m_tasks;
};

class LogTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    explicit LogTableModel(QObject *parent = nullptr);

    void setEntries(const QList<LogEntry> &entries);
    QList<LogEntry> entries() const { return m_entries; }
    LogEntry entryAt(int row) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QList<LogEntry> m_entries;
};

class WarehouseMapModel : public QObject
{
    Q_OBJECT

public:
    explicit WarehouseMapModel(QObject *parent = nullptr);

    void setMap(const WarehouseMap &map);
    WarehouseMap map() const { return m_map; }
    WarehouseCell cellByAddress(const QString &address) const;

signals:
    void mapChanged();

private:
    WarehouseMap m_map;
};
