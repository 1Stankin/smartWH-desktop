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
    return status == TaskStatus::Done ? QStringLiteral("done") : QStringLiteral("new");
}

QString taskStatusLabel(TaskStatus status)
{
    return status == TaskStatus::Done
        ? QCoreApplication::translate("Domain", "Выполнено")
        : QCoreApplication::translate("Domain", "Новое");
}

TaskStatus taskStatusFromKey(const QString &key)
{
    const QString value = normalized(key);
    if (value == QStringLiteral("done") || value == QStringLiteral("completed")
        || value == QStringLiteral("complete")) {
        return TaskStatus::Done;
    }
    return TaskStatus::New;
}
