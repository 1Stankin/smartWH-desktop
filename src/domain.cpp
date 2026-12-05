#include "domain.h"

#include <QCoreApplication>

namespace {
QString normalized(const QString &value)
{
    QString result = value.trimmed().toLower();
    result.replace(QLatin1Char('-'), QLatin1Char('_'));
    return result;
}
}

QString normalizeAddress(const QString &address)
{
    QString result = address.trimmed().toUpper();
    for (QChar &ch : result) {
        switch (ch.unicode()) {
        case 0x0410: ch = QLatin1Char('A'); break;
        case 0x0411: ch = QLatin1Char('B'); break;
        case 0x0412: ch = QLatin1Char('B'); break;
        case 0x0413: ch = QLatin1Char('G'); break;
        case 0x0415: ch = QLatin1Char('E'); break;
        case 0x041A: ch = QLatin1Char('K'); break;
        case 0x041C: ch = QLatin1Char('M'); break;
        case 0x041D: ch = QLatin1Char('H'); break;
        case 0x041E: ch = QLatin1Char('O'); break;
        case 0x0420: ch = QLatin1Char('P'); break;
        case 0x0421: ch = QLatin1Char('C'); break;
        case 0x0422: ch = QLatin1Char('T'); break;
        case 0x0423: ch = QLatin1Char('Y'); break;
        case 0x0425: ch = QLatin1Char('X'); break;
        default: break;
        }
    }
    return result;
}

QString taskTypeKey(TaskType type)
{
    switch (type) {
    case TaskType::Place:
        return QStringLiteral("place");
    case TaskType::Move:
        return QStringLiteral("move");
    case TaskType::Pick:
        break;
    }
    return QStringLiteral("pick");
}

QString taskTypeLabel(TaskType type)
{
    switch (type) {
    case TaskType::Place:
        return QCoreApplication::translate("Domain", "Размещение");
    case TaskType::Move:
        return QCoreApplication::translate("Domain", "Перемещение");
    case TaskType::Pick:
        return QCoreApplication::translate("Domain", "Отбор");
    }
    return {};
}

TaskType taskTypeFromKey(const QString &key)
{
    const QString value = normalized(key);
    if (value == QStringLiteral("place") || value == QStringLiteral("putaway")
        || value == QStringLiteral("put_away") || value == QStringLiteral("inbound")) {
        return TaskType::Place;
    }
    if (value == QStringLiteral("move") || value == QStringLiteral("transfer"))
        return TaskType::Move;
    return TaskType::Pick;
}

bool taskTypeHasSource(TaskType type)
{
    return type == TaskType::Move || type == TaskType::Pick;
}

bool taskTypeHasTarget(TaskType type)
{
    return type == TaskType::Move || type == TaskType::Place;
}

QString taskStatusKey(TaskStatus status)
{
    switch (status) {
    case TaskStatus::Done:
        return QStringLiteral("done");
    case TaskStatus::Cancelled:
        return QStringLiteral("cancelled");
    case TaskStatus::New:
        break;
    }
    return QStringLiteral("new");
}

QString taskStatusLabel(TaskStatus status)
{
    switch (status) {
    case TaskStatus::Done:
        return QCoreApplication::translate("Domain", "Выполнено");
    case TaskStatus::Cancelled:
        return QCoreApplication::translate("Domain", "Отменено");
    case TaskStatus::New:
        break;
    }
    return QCoreApplication::translate("Domain", "Новое");
}

TaskStatus taskStatusFromKey(const QString &key)
{
    const QString value = normalized(key);
    if (value == QStringLiteral("done") || value == QStringLiteral("completed")
        || value == QStringLiteral("complete")) {
        return TaskStatus::Done;
    }
    if (value == QStringLiteral("cancelled") || value == QStringLiteral("canceled"))
        return TaskStatus::Cancelled;
    return TaskStatus::New;
}

QString warehouseKindLabel(const QString &kind)
{
    const QString value = normalized(kind);
    if (value == QStringLiteral("pick_face"))
        return QCoreApplication::translate("Domain", "Зона отбора");
    if (value == QStringLiteral("storage"))
        return QCoreApplication::translate("Domain", "Хранение");
    if (value == QStringLiteral("rack"))
        return QCoreApplication::translate("Domain", "Стеллаж");
    if (value == QStringLiteral("staging"))
        return QCoreApplication::translate("Domain", "Приёмка");
    if (value == QStringLiteral("dock"))
        return QCoreApplication::translate("Domain", "Отгрузка");
    if (value == QStringLiteral("aisle"))
        return QCoreApplication::translate("Domain", "Проход");
    return kind;
}
