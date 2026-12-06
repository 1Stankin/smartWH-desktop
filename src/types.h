#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QVariant>

enum class DatasetAction { Idle, Importing, Exporting };

namespace ModelRoles {
enum Role {
    IdRole = Qt::UserRole + 1,
    StatusRole,
    AddressRole,
    TotalRole,
    SortRole
};
}

struct Product {
    QString sku;
    QString name;
    QString barcode;
    QString unit;
    QString category;
    int total = 0;
    QString sourceName;
};

struct StockRecord {
    QString address;
    QString zone;
    int quantity = 0;
};

struct CellStock {
    QString sku;
    QString name;
    QString barcode;
    QString unit;
    QString category;
    QString lot;
    int quantity = 0;
};

struct WarehouseCell {
    QString address;
    QString zone;
    QString kind;
    int aisle = 0;
    int row = 0;
    int column = 0;
    int capacity = 0;
    int total = 0;
    int fillPercent = 0;
    QList<CellStock> rows;

    int reserved = 0;

    int freeCapacity() const { return qMax(0, qMax(0, capacity - total) - reserved); }
    bool isValid() const { return !address.isEmpty(); }
};

struct WarehouseZone {
    QString name;
    int rows = 0;
    int columns = 0;
    QList<WarehouseCell> cells;
};

struct WarehouseMap {
    QList<WarehouseZone> zones;
    QString resetToken;

    bool isValid() const { return !zones.isEmpty(); }

    int cellCount() const
    {
        int count = 0;
        for (const WarehouseZone &zone : zones)
            count += zone.cells.size();
        return count;
    }

    int occupiedCount() const
    {
        int count = 0;
        for (const WarehouseZone &zone : zones) {
            for (const WarehouseCell &cell : zone.cells) {
                if (cell.total > 0)
                    ++count;
            }
        }
        return count;
    }

    WarehouseCell cellByAddress(const QString &address) const
    {
        for (const WarehouseZone &zone : zones) {
            for (const WarehouseCell &cell : zone.cells) {
                if (cell.address.compare(address, Qt::CaseInsensitive) == 0)
                    return cell;
            }
        }
        return {};
    }
};

enum class TaskType { Place, Move, Pick };
enum class TaskStatus { New, Done, Cancelled };

struct TaskDraft {
    TaskType type = TaskType::Pick;
    QString sku;
    QString productName;
    QString fromAddress;
    QString toAddress;
    int quantity = 1;
};

struct Task {
    QString id;
    TaskType type = TaskType::Pick;
    QString typeLabel;
    QString fromAddress;
    QString toAddress;
    int quantity = 0;
    TaskStatus status = TaskStatus::New;
    QString sku;
    QString productName;
    QString barcode;
    QString unit;
    QDateTime createdAt;
    QDateTime doneAt;
    QDateTime cancelledAt;
    QString scannedCode;
    QString scannedAddress;
    QString uid;
    int plannedQuantity = 0;
};

struct LogEntry {
    QString id;
    QString taskId;
    TaskType type = TaskType::Pick;
    QString fromAddress;
    QString toAddress;
    QString productName;
    int quantity = 0;
    QDateTime timestamp;
    QString employeeName;
};
