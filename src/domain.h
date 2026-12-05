#pragma once

#include "types.h"

QString normalizeAddress(const QString &address);
QString taskTypeKey(TaskType type);
QString taskTypeLabel(TaskType type);
TaskType taskTypeFromKey(const QString &key);
bool taskTypeHasSource(TaskType type);
bool taskTypeHasTarget(TaskType type);

QString taskStatusKey(TaskStatus status);
QString taskStatusLabel(TaskStatus status);
QString warehouseKindLabel(const QString &kind);
TaskStatus taskStatusFromKey(const QString &key);
