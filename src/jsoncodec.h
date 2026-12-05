#pragma once

#include "types.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace JsonCodec {

QJsonArray arrayFromPayload(const QByteArray &payload, bool *ok, QString *error);
QJsonObject objectFromPayload(const QByteArray &payload, bool *ok, QString *error);
WarehouseMap stateFromPayload(const QByteArray &payload, bool *ok, QString *error);

Product productFromJson(const QJsonObject &object);
CellStock cellStockFromJson(const QJsonObject &object);
WarehouseCell cellFromJson(const QJsonObject &object);
Task taskFromJson(const QJsonObject &object);
LogEntry logEntryFromJson(const QJsonObject &object);

QJsonObject taskDraftToJson(const TaskDraft &draft);

}
