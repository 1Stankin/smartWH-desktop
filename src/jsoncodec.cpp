#include "jsoncodec.h"
#include "domain.h"

#include <QDateTime>
#include <QHash>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>

#include <initializer_list>
#include <limits>

namespace {

QString stringValue(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        const QJsonValue value = object.value(QLatin1String(key));
        if (value.isString())
            return value.toString();
        if (value.isDouble()) {
            const double number = value.toDouble();
            if (number == static_cast<qlonglong>(number))
                return QString::number(static_cast<qlonglong>(number));
            return QString::number(number);
        }
        if (value.isBool())
            return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    }
    return {};
}

int intValue(const QJsonObject &object, std::initializer_list<const char *> keys, int fallback)
{
    for (const char *key : keys) {
        const QJsonValue value = object.value(QLatin1String(key));
        if (value.isDouble())
            return value.toInt();
        if (value.isString()) {
            bool ok = false;
            const int result = value.toString().toInt(&ok);
            if (ok)
                return result;
        }
    }
    return fallback;
}

QDateTime dateTimeValue(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        const QJsonValue value = object.value(QLatin1String(key));
        if (!value.isString())
            continue;
        const QString text = value.toString().trimmed();
        if (text.isEmpty())
            continue;
        QDateTime result = QDateTime::fromString(text, Qt::ISODateWithMs);
        if (!result.isValid())
            result = QDateTime::fromString(text, Qt::ISODate);
        if (result.isValid())
            return result;
    }
    return {};
}

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

}

namespace JsonCodec {

QJsonArray arrayFromPayload(const QByteArray &payload, bool *ok, QString *error)
{
    if (ok)
        *ok = false;
    setError(error, {});

    if (payload.trimmed().isEmpty()) {
        if (ok)
            *ok = true;
        return {};
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(error, QStringLiteral("Некорректный JSON: %1").arg(parseError.errorString()));
        return {};
    }
    if (document.isArray()) {
        if (ok)
            *ok = true;
        return document.array();
    }
    if (!document.isObject()) {
        setError(error, QStringLiteral("Ожидался массив в ответе сервера"));
        return {};
    }

    const QJsonObject root = document.object();
    const char *keys[] = {"items", "data", "results", "entries", "tasks", "products", "cells"};
    for (const char *key : keys) {
        const QJsonValue value = root.value(QLatin1String(key));
        if (value.isArray()) {
            if (ok)
                *ok = true;
            return value.toArray();
        }
    }

    setError(error, QStringLiteral("Ответ сервера не содержит списка"));
    return {};
}

QJsonObject objectFromPayload(const QByteArray &payload, bool *ok, QString *error)
{
    if (ok)
        *ok = false;
    setError(error, {});

    if (payload.trimmed().isEmpty()) {
        if (ok)
            *ok = true;
        return {};
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(error, QStringLiteral("Некорректный JSON: %1").arg(parseError.errorString()));
        return {};
    }
    if (!document.isObject()) {
        setError(error, QStringLiteral("Ожидался объект в ответе сервера"));
        return {};
    }

    QJsonObject object = document.object();
    const char *keys[] = {"data", "item", "task", "result"};
    for (const char *key : keys) {
        const QJsonValue value = object.value(QLatin1String(key));
        if (value.isObject() && !object.contains(QStringLiteral("id"))) {
            object = value.toObject();
            break;
        }
    }
    if (ok)
        *ok = true;
    return object;
}

WarehouseMap stateFromPayload(const QByteArray &payload, bool *ok, QString *error)
{
    if (ok)
        *ok = false;
    setError(error, {});

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(error, QStringLiteral("Некорректный JSON состояния: %1")
                          .arg(parseError.errorString()));
        return {};
    }
    if (!document.isObject()) {
        setError(error, QStringLiteral("Ожидалось состояние склада"));
        return {};
    }

    QJsonObject root = document.object();
    if (!root.value(QStringLiteral("cells")).isArray()
        && root.value(QStringLiteral("data")).isObject()) {
        root = root.value(QStringLiteral("data")).toObject();
    }
    const QJsonValue cellsValue = root.value(QStringLiteral("cells"));
    if (!cellsValue.isArray()) {
        setError(error, QStringLiteral("В ответе нет массива cells"));
        return {};
    }

    WarehouseMap map;
    map.resetToken = root.value(QStringLiteral("reset_token")).toString();
    qint64 totalUnits = 0;
    qint64 totalCapacity = 0;
    QHash<QString, int> zoneIndexes;
    for (const QJsonValue &value : cellsValue.toArray()) {
        if (!value.isObject())
            continue;
        const auto object = value.toObject();
        const auto cell = cellFromJson(object);
        totalUnits += cell.total;
        totalCapacity += cell.capacity;
        if (object.value("total").toInt(-1) < 0 || cell.capacity < 0 || cell.reserved < 0
            || totalUnits > std::numeric_limits<int>::max()
            || totalCapacity > std::numeric_limits<int>::max()) {
            setError(error, QStringLiteral("Некорректное количество или вместимость склада."));
            return {};
        }
        if (cell.address.isEmpty())
            continue;

        int index = zoneIndexes.value(cell.zone, -1);
        if (index < 0) {
            WarehouseZone zone;
            zone.name = cell.zone;
            map.zones.append(zone);
            index = map.zones.size() - 1;
            zoneIndexes.insert(cell.zone, index);
        }

        WarehouseZone &zone = map.zones[index];
        zone.cells.append(cell);
        zone.rows = qMax(zone.rows, cell.row);
        zone.columns = qMax(zone.columns, cell.column);
    }

    if (ok)
        *ok = true;
    return map;
}

Product productFromJson(const QJsonObject &object)
{
    Product product;
    product.sku = stringValue(object, {"sku"});
    product.name = stringValue(object, {"name"});
    product.sourceName = stringValue(object, {"source_name"});
    product.barcode = stringValue(object, {"barcode"});
    product.unit = stringValue(object, {"unit"});
    product.category = stringValue(object, {"category"});
    product.total = intValue(object, {"total", "qty"}, 0);
    return product;
}

CellStock cellStockFromJson(const QJsonObject &object)
{
    CellStock row;
    row.sku = stringValue(object, {"sku"});
    row.name = stringValue(object, {"name", "product_name"});
    row.barcode = stringValue(object, {"barcode"});
    row.unit = stringValue(object, {"unit"});
    row.category = stringValue(object, {"category"});
    row.lot = stringValue(object, {"lot"});
    row.quantity = intValue(object, {"qty", "quantity"}, 0);
    return row;
}

WarehouseCell cellFromJson(const QJsonObject &object)
{
    WarehouseCell cell;
    cell.address = stringValue(object, {"address"});
    cell.zone = stringValue(object, {"zone"});
    cell.kind = stringValue(object, {"kind"});
    cell.aisle = intValue(object, {"aisle"}, 0);
    cell.row = intValue(object, {"row"}, 0);
    cell.column = intValue(object, {"col", "column"}, 0);
    cell.reserved = intValue(object, {"reserved"}, 0);
    cell.capacity = intValue(object, {"capacity"}, 0);
    cell.total = intValue(object, {"total"}, 0);
    cell.fillPercent = intValue(object, {"fill_percent", "fillPercent"}, 0);

    const QJsonValue rowsValue = object.value(QStringLiteral("rows"));
    if (rowsValue.isArray()) {
        for (const QJsonValue &value : rowsValue.toArray()) {
            if (value.isObject())
                cell.rows.append(cellStockFromJson(value.toObject()));
        }
    }
    return cell;
}

Task taskFromJson(const QJsonObject &object)
{
    Task task;
    task.id = stringValue(object, {"id"});
    task.type = taskTypeFromKey(stringValue(object, {"type"}));
    task.typeLabel = stringValue(object, {"type_label"});
    if (task.typeLabel.isEmpty())
        task.typeLabel = taskTypeLabel(task.type);
    task.fromAddress = stringValue(object, {"from_address"});
    task.toAddress = stringValue(object, {"to_address"});
    task.uid = object.value(QStringLiteral("task_uid")).toString();
    task.quantity = intValue(object, {"actual_qty", "qty", "quantity"}, 0);
    task.plannedQuantity = intValue(object, {"planned_qty"}, task.quantity);
    task.status = taskStatusFromKey(stringValue(object, {"status"}));
    task.sku = stringValue(object, {"sku"});
    task.productName = stringValue(object, {"product_name"});
    task.barcode = stringValue(object, {"barcode"});
    task.unit = stringValue(object, {"unit"});
    task.createdAt = dateTimeValue(object, {"created_at", "createdAt"});
    task.doneAt = dateTimeValue(object, {"done_at", "doneAt"});
    task.cancelledAt = dateTimeValue(object, {"cancelled_at", "cancelledAt"});
    task.scannedCode = stringValue(object, {"scanned_code"});
    task.scannedAddress = stringValue(object, {"scanned_address"});
    return task;
}

LogEntry logEntryFromJson(const QJsonObject &object)
{
    LogEntry entry;
    entry.id = stringValue(object, {"id"});
    entry.taskId = stringValue(object, {"task_id"});
    entry.type = taskTypeFromKey(stringValue(object, {"type"}));
    entry.fromAddress = stringValue(object, {"from_address"});
    entry.toAddress = stringValue(object, {"to_address"});
    entry.productName = stringValue(object, {"product_name"});
    entry.quantity = intValue(object, {"qty", "quantity"}, 0);
    entry.employeeName = object.value(QStringLiteral("employee_name")).toString();
    entry.timestamp = dateTimeValue(object, {"ts", "timestamp"});
    return entry;
}

QJsonObject taskDraftToJson(const TaskDraft &draft)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), taskTypeKey(draft.type));
    object.insert(QStringLiteral("sku"), draft.sku);
    object.insert(QStringLiteral("qty"), draft.quantity);
    if (!draft.fromAddress.isEmpty())
        object.insert(QStringLiteral("from_address"), draft.fromAddress);
    if (!draft.toAddress.isEmpty())
        object.insert(QStringLiteral("to_address"), draft.toAddress);
    return object;
}

}
