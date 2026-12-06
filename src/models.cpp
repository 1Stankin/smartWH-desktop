#include "models.h"
#include "domain.h"
#include "theme.h"

#include <QCollator>
#include <QDateTime>
#include <QHeaderView>
#include <QSortFilterProxyModel>
#include <QTableView>

namespace {

QString dash(const QString &value)
{
    return value.isEmpty() ? QStringLiteral("—") : value;
}

QString dateText(const QDateTime &value, bool withSeconds = false)
{
    if (!value.isValid())
        return QStringLiteral("—");
    return value.toLocalTime().toString(withSeconds
                                           ? QStringLiteral("dd.MM.yyyy HH:mm:ss")
                                           : QStringLiteral("dd.MM.yyyy HH:mm"));
}

class WarehouseTableSort : public QSortFilterProxyModel
{
public:
    explicit WarehouseTableSort(QObject *parent)
        : QSortFilterProxyModel(parent), m_collator(QLocale(QLocale::Russian))
    {
        m_collator.setCaseSensitivity(Qt::CaseInsensitive);
        m_collator.setNumericMode(true);
        setSortRole(ModelRoles::SortRole);
    }

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override
    {
        const QVariant value = left.data(sortRole());
        if (value.userType() == QMetaType::QString)
            return m_collator.compare(value.toString(), right.data(sortRole()).toString()) < 0;
        return QSortFilterProxyModel::lessThan(left, right);
    }

private:
    QCollator m_collator;
};

}

void setSortableTableModel(QTableView *view, QAbstractItemModel *model,
                           int initialColumn, Qt::SortOrder initialOrder)
{
    auto *proxy = qobject_cast<QSortFilterProxyModel *>(view->model());
    if (!proxy) {
        proxy = new WarehouseTableSort(view);
        view->setModel(proxy);
        view->horizontalHeader()->setSortIndicator(initialColumn, initialOrder);
        view->setSortingEnabled(true);
    }
    proxy->setSourceModel(model);
}

ProductTableModel::ProductTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void ProductTableModel::setProducts(const QList<Product> &products)
{
    beginResetModel();
    m_products = products;
    endResetModel();
}

void ProductTableModel::setStockTotals(const QHash<QString, int> &totals)
{
    bool changed = false;
    for (Product &product : m_products) {
        const int total = totals.value(product.sku);
        if (product.total != total) {
            product.total = total;
            changed = true;
        }
    }

    if (changed)
        emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1),
                         {Qt::DisplayRole, Qt::ToolTipRole, ModelRoles::SortRole});
}

Product ProductTableModel::productAt(int row) const
{
    if (row < 0 || row >= m_products.size())
        return {};
    return m_products.at(row);
}

int ProductTableModel::rowForSku(const QString &sku) const
{
    for (int row = 0; row < m_products.size(); ++row) {
        if (m_products.at(row).sku == sku)
            return row;
    }
    return -1;
}

int ProductTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_products.size();
}

int ProductTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : 4;
}

QVariant ProductTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_products.size())
        return {};
    const Product &product = m_products.at(index.row());

    if (role == ModelRoles::SortRole) {
        if (index.column() == 3)
            return product.total;
        role = Qt::DisplayRole;
    }

    if (role == ModelRoles::IdRole)
        return product.sku;
    if (role == Qt::ToolTipRole) {
        return QStringLiteral("%1\n%2\n%3\nШтрихкод: %4\nВсего: %5 %6")
            .arg(product.sku, product.name, product.category, product.barcode)
            .arg(product.total)
            .arg(product.unit);
    }
    if (role == Qt::FontRole && (index.column() == 0 || index.column() == 3))
        return Theme::monoFont();
    if (role == Qt::TextAlignmentRole && index.column() == 3)
        return int(Qt::AlignCenter);
    if (role != Qt::DisplayRole)
        return {};

    switch (index.column()) {
    case 0:
        return dash(product.sku);
    case 1:
        return dash(product.name);
    case 2:
        return dash(product.category);
    case 3:
        return product.unit.isEmpty()
            ? QString::number(product.total)
            : QStringLiteral("%1 %2").arg(product.total).arg(product.unit);
    default:
        return {};
    }
}

QVariant ProductTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return {};
    if (orientation == Qt::Vertical)
        return section + 1;
    switch (section) {
    case 0:
        return tr("SKU");
    case 1:
        return tr("Наименование");
    case 2:
        return tr("Категория");
    case 3:
        return tr("Остаток");
    default:
        return {};
    }
}

StockTableModel::StockTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void StockTableModel::setRecords(const QList<StockRecord> &records)
{
    if (m_records.size() == records.size()) {
        bool same = true;
        for (int i = 0; i < records.size(); ++i) {
            if (m_records.at(i).address != records.at(i).address
                || m_records.at(i).zone != records.at(i).zone
                || m_records.at(i).quantity != records.at(i).quantity) {
                same = false;
                break;
            }
        }
        if (same)
            return;
    }
    beginResetModel();
    m_records = records;
    endResetModel();
}

void StockTableModel::clear()
{
    setRecords({});
}

StockRecord StockTableModel::recordAt(int row) const
{
    if (row < 0 || row >= m_records.size())
        return {};
    return m_records.at(row);
}

int StockTableModel::rowForAddress(const QString &address) const
{
    for (int row = 0; row < m_records.size(); ++row) {
        if (m_records.at(row).address.compare(address, Qt::CaseInsensitive) == 0)
            return row;
    }
    return -1;
}

int StockTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_records.size();
}

int StockTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : 3;
}

QVariant StockTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_records.size())
        return {};
    const StockRecord &record = m_records.at(index.row());
    if (role == ModelRoles::SortRole)
        role = Qt::DisplayRole;

    if (role == ModelRoles::IdRole)
        return record.address;
    if (role == Qt::FontRole && (index.column() == 0 || index.column() == 2))
        return Theme::monoFont();
    if (role == Qt::TextAlignmentRole && index.column() == 2)
        return int(Qt::AlignCenter);
    if (role == Qt::ToolTipRole) {
        return QStringLiteral("%1 · зона %2\nОстаток: %3")
            .arg(record.address, record.zone)
            .arg(record.quantity);
    }
    if (role != Qt::DisplayRole)
        return {};

    switch (index.column()) {
    case 0:
        return dash(record.address);
    case 1:
        return dash(record.zone);
    case 2:
        return record.quantity;
    default:
        return {};
    }
}

QVariant StockTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return {};
    if (orientation == Qt::Vertical)
        return section + 1;
    switch (section) {
    case 0:
        return tr("Адрес");
    case 1:
        return tr("Зона");
    case 2:
        return tr("Остаток");
    default:
        return {};
    }
}

TaskTableModel::TaskTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        if (!m_tasks.isEmpty()) {
            emit dataChanged(index(0, 6), index(m_tasks.size() - 1, 6),
                             {Qt::ForegroundRole});
        }
    });
}

void TaskTableModel::setTasks(const QList<Task> &tasks)
{
    if (m_tasks.size() == tasks.size()) {
        bool same = true;
        for (int i = 0; i < tasks.size(); ++i) {
            const Task &a = m_tasks.at(i);
            const Task &b = tasks.at(i);
            if (a.id != b.id || a.uid != b.uid || a.plannedQuantity != b.plannedQuantity
                || a.type != b.type || a.fromAddress != b.fromAddress
                || a.toAddress != b.toAddress || a.quantity != b.quantity
                || a.status != b.status || a.sku != b.sku
                || a.productName != b.productName || a.createdAt != b.createdAt
                || a.doneAt != b.doneAt) {
                same = false;
                break;
            }
        }
        if (same)
            return;
    }
    beginResetModel();
    m_tasks = tasks;
    endResetModel();
}

Task TaskTableModel::taskAt(int row) const
{
    if (row < 0 || row >= m_tasks.size())
        return {};
    return m_tasks.at(row);
}

int TaskTableModel::rowForId(const QString &id) const
{
    for (int row = 0; row < m_tasks.size(); ++row) {
        if (m_tasks.at(row).id == id)
            return row;
    }
    return -1;
}

int TaskTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_tasks.size();
}

int TaskTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : 8;
}

QVariant TaskTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_tasks.size())
        return {};
    const Task &task = m_tasks.at(index.row());

    if (role == ModelRoles::SortRole) {
        if (index.column() == 0)
            return task.id;
        if (index.column() == 5)
            return task.quantity;
        if (index.column() == 7)
            return task.createdAt;
        role = Qt::DisplayRole;
    }

    if (role == ModelRoles::IdRole)
        return task.id;
    if (role == ModelRoles::StatusRole)
        return int(task.status);
    if (role == Qt::ForegroundRole && index.column() == 6) {
        switch (task.status) {
        case TaskStatus::Done:
            return Theme::instance().color(Theme::Role::Success);
        case TaskStatus::Cancelled:
            return Theme::instance().color(Theme::Role::Gray);
        case TaskStatus::New:
            return Theme::instance().color(Theme::Role::Warning);
        }
    }
    if (role == Qt::FontRole && (index.column() == 0 || index.column() == 3
                                 || index.column() == 4 || index.column() == 5)) {
        return Theme::monoFont();
    }
    if (role == Qt::TextAlignmentRole && index.column() == 5)
        return int(Qt::AlignCenter);
    if (role == Qt::ToolTipRole) {
        QString text = QStringLiteral("%1 · %2\nSKU: %3")
                           .arg(task.productName, task.barcode, task.sku);
        if (task.doneAt.isValid())
            text += QStringLiteral("\nВыполнено: %1").arg(dateText(task.doneAt));
        if (task.cancelledAt.isValid())
            text += QStringLiteral("\nОтменено: %1").arg(dateText(task.cancelledAt));
        return text;
    }
    if (role != Qt::DisplayRole)
        return {};

    switch (index.column()) {
    case 0:
        return task.id.isEmpty() ? QStringLiteral("—") : QStringLiteral("#%1").arg(task.id);
    case 1:
        return task.typeLabel.isEmpty() ? taskTypeLabel(task.type) : task.typeLabel;
    case 2:
        return dash(task.productName);
    case 3:
        return dash(task.fromAddress);
    case 4:
        return dash(task.toAddress);
    case 5:
        if (task.status == TaskStatus::Done && task.plannedQuantity > 0)
            return tr("План %1 · факт %2 %3").arg(task.plannedQuantity).arg(task.quantity).arg(task.unit);
        return task.unit.isEmpty()
            ? QString::number(task.quantity)
            : QStringLiteral("%1 %2").arg(task.quantity).arg(task.unit);
    case 6:
        return taskStatusLabel(task.status);
    case 7:
        return dateText(task.createdAt);
    default:
        return {};
    }
}

QVariant TaskTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return {};
    if (orientation == Qt::Vertical)
        return section + 1;
    switch (section) {
    case 0:
        return tr("№");
    case 1:
        return tr("Операция");
    case 2:
        return tr("Товар");
    case 3:
        return tr("Откуда");
    case 4:
        return tr("Куда");
    case 5:
        return tr("Кол-во");
    case 6:
        return tr("Статус");
    case 7:
        return tr("Создано");
    default:
        return {};
    }
}

LogTableModel::LogTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void LogTableModel::setEntries(const QList<LogEntry> &entries)
{
    if (m_entries.size() == entries.size()) {
        bool same = true;
        for (int i = 0; i < entries.size(); ++i) {
            const LogEntry &a = m_entries.at(i);
            const LogEntry &b = entries.at(i);
            if (a.id != b.id || a.taskId != b.taskId || a.type != b.type
                || a.productName != b.productName || a.fromAddress != b.fromAddress
                || a.toAddress != b.toAddress || a.quantity != b.quantity
                || a.timestamp != b.timestamp || a.employeeName != b.employeeName) {
                same = false;
                break;
            }
        }
        if (same)
            return;
    }
    beginResetModel();
    m_entries = entries;
    endResetModel();
}

LogEntry LogTableModel::entryAt(int row) const
{
    if (row < 0 || row >= m_entries.size())
        return {};
    return m_entries.at(row);
}

int LogTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

int LogTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : 7;
}

QVariant LogTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size())
        return {};
    const LogEntry &entry = m_entries.at(index.row());

    if (role == ModelRoles::SortRole) {
        if (index.column() == 0)
            return entry.timestamp;
        role = Qt::DisplayRole;
    }

    if (role == ModelRoles::IdRole)
        return entry.id;
    if (role == Qt::FontRole && (index.column() == 0 || index.column() == 3
                                 || index.column() == 4 || index.column() == 5)) {
        return Theme::monoFont();
    }
    if (role == Qt::TextAlignmentRole && index.column() == 5)
        return int(Qt::AlignCenter);
    if (role == Qt::ToolTipRole)
        return QStringLiteral("Задание #%1 · запись #%2").arg(entry.taskId, entry.id);
    if (role != Qt::DisplayRole)
        return {};

    switch (index.column()) {
    case 0:
        return dateText(entry.timestamp, true);
    case 1:
        return taskTypeLabel(entry.type);
    case 2:
        return dash(entry.productName);
    case 3:
        return dash(entry.fromAddress);
    case 4:
        return dash(entry.toAddress);
    case 5:
        return entry.quantity;
    case 6:
        return dash(entry.employeeName);
    default:
        return {};
    }
}

QVariant LogTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return {};
    if (orientation == Qt::Vertical)
        return section + 1;
    switch (section) {
    case 0:
        return tr("Время");
    case 1:
        return tr("Операция");
    case 2:
        return tr("Товар");
    case 3:
        return tr("Откуда");
    case 4:
        return tr("Куда");
    case 5:
        return tr("Кол-во");
    case 6:
        return tr("Исполнитель");
    default:
        return {};
    }
}

WarehouseMapModel::WarehouseMapModel(QObject *parent)
    : QObject(parent)
{
}

void WarehouseMapModel::setMap(const WarehouseMap &map)
{
    m_map = map;
    emit mapChanged();
}

WarehouseCell WarehouseMapModel::cellByAddress(const QString &address) const
{
    return m_map.cellByAddress(address);
}
