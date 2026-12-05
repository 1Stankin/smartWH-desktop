#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QUrlQuery>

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

    quint64 serverGeneration() const { return m_serverGeneration; }
    void invalidateWarehouseRequests() { ++m_serverGeneration; }
    static bool isSuccess(QNetworkReply *reply);
    static QString errorMessage(QNetworkReply *reply);

signals:
    void connectionStateChanged(bool online);

private:
    QNetworkReply *send(const QByteArray &verb, const QString &path, const QByteArray &body);
    QUrl endpoint(const QString &path) const;
    QNetworkRequest makeRequest(const QUrl &url) const;
    void track(QNetworkReply *reply);

    AppConfig *m_config = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    QString m_baseUrl;
    quint64 m_serverGeneration = 0;
};
