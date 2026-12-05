#pragma once

#include "connectionstatus.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QUrlQuery>
#include <QTimer>

class AppConfig;
class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

class ApiClient : public QObject
{
    Q_OBJECT

public:
    explicit ApiClient(AppConfig *config, QObject *parent = nullptr);

    QNetworkReply *get(const QString &path, const QUrlQuery &query = QUrlQuery());
    QNetworkReply *post(const QString &path, const QJsonObject &body);
    QNetworkReply *post(const QString &path, const QJsonArray &body);
    QNetworkReply *post(const QString &path, const QByteArray &body, const QByteArray &contentType);
    QNetworkReply *patch(const QString &path, const QJsonObject &body);

    QNetworkReply *deleteResource(const QString &path);

    void startHealthMonitoring(int intervalMs = 15000);
    quint64 serverGeneration() const { return m_serverGeneration; }
    void invalidateWarehouseRequests() { ++m_serverGeneration; }
    static bool isSuccess(QNetworkReply *reply);
    static QString errorMessage(QNetworkReply *reply);

signals:
    void connectionStateChanged(ConnectionStatus status);

private:
    QNetworkReply *send(const QByteArray &verb, const QString &path, const QByteArray &body);
    QUrl endpoint(const QString &path) const;
    QNetworkRequest makeRequest(const QUrl &url) const;
    void checkHealth();
    void resetHealthMonitor();

    AppConfig *m_config = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    QString m_baseUrl;
    QTimer m_healthTimer;
    QNetworkReply *m_healthReply = nullptr;
    ConnectionStatus m_healthStatus = ConnectionStatus::Checking;
    quint64 m_serverGeneration = 0;
};
