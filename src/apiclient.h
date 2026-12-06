#pragma once

#include "connectionstatus.h"

#include <QDateTime>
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

    QNetworkReply *getSnapshot(const QString &path);
    void keepSnapshotTag(const QString &path, QNetworkReply *reply);
    QNetworkReply *taskRequest(const QString &path, const QJsonObject &body,
                               const QString &taskUid = {}, bool deleting = false);
    bool acceptWarehouse(const QString &token);
    QString warehouseToken() const { return m_warehouseToken; }
    QString serverAddress() const;
    QString accountLogin() const { return m_login; }
    QDateTime sessionExpiry() const { return m_expiry; }

    bool canSendCredentials() const;
    bool usesRemoteHttp() const;
    bool signedIn() const { return !m_sessionToken.isEmpty(); }
    bool isAdmin() const { return m_role == QStringLiteral("admin"); }
    QString accountName() const { return m_accountName; }
    bool setSession(const QJsonObject &session);
    void clearSession();

    void startHealthMonitoring(int intervalMs = 15000);
    quint64 serverGeneration() const { return m_serverGeneration; }
    void invalidateWarehouseRequests();
    static bool isSuccess(QNetworkReply *reply);
    static QString errorMessage(QNetworkReply *reply);

signals:
    void sessionChanged();
    void serverChanged();
    void warehouseChanged();
    void sessionExpired();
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
    QByteArray m_sessionToken;
    QHash<QString, QByteArray> m_snapshotTags;
    QString m_warehouseToken;
    QString m_login;
    QDateTime m_expiry;
    QTimer m_expiryTimer;
    QString m_accountName;
    QString m_role;
    QTimer m_healthTimer;
    QNetworkReply *m_healthReply = nullptr;
    ConnectionStatus m_healthStatus = ConnectionStatus::Checking;
    quint64 m_serverGeneration = 0;
};
