#pragma once

#include <QObject>

enum class ConnectionStatus { Checking, Online, Offline };

inline QString connectionStatusProperty(ConnectionStatus status)
{
    switch (status) {
    case ConnectionStatus::Online: return QStringLiteral("online");
    case ConnectionStatus::Offline: return QStringLiteral("offline");
    default: return QStringLiteral("pending");
    }
}

inline QString connectionStatusText(ConnectionStatus status)
{
    switch (status) {
    case ConnectionStatus::Online: return QObject::tr("Сервер доступен");
    case ConnectionStatus::Offline: return QObject::tr("Сервер недоступен");
    default: return QObject::tr("Проверяем связь…");
    }
}
