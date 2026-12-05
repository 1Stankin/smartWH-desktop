#include "apiclient.h"
#include "appconfig.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

ApiClient::ApiClient(AppConfig *config, QObject *parent)
    : QObject(parent)
    , m_config(config)
    , m_network(new QNetworkAccessManager(this))
    , m_baseUrl(config->baseUrl())
{
    connect(&m_healthTimer, &QTimer::timeout, this, &ApiClient::checkHealth);
    connect(m_config, &AppConfig::changed, this, [this] {
        if (m_baseUrl != m_config->baseUrl()) {
            m_baseUrl = m_config->baseUrl();
            ++m_serverGeneration;
            if (m_healthTimer.isActive())
                resetHealthMonitor();
        }
    });
}

QNetworkReply *ApiClient::get(const QString &path, const QUrlQuery &query)
{
    QUrl url = endpoint(path);
    if (!query.isEmpty())
        url.setQuery(query);
    return m_network->get(makeRequest(url));
}

QNetworkReply *ApiClient::post(const QString &path, const QJsonObject &body)
{
    return send("POST", path, QJsonDocument(body).toJson(QJsonDocument::Compact));
}

QNetworkReply *ApiClient::post(const QString &path, const QJsonArray &body)
{
    return send("POST", path, QJsonDocument(body).toJson(QJsonDocument::Compact));
}

QNetworkReply *ApiClient::post(const QString &path, const QByteArray &body, const QByteArray &contentType)
{
    QNetworkRequest request = makeRequest(endpoint(path));
    request.setRawHeader("Content-Type", contentType);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setTransferTimeout(120000);
#endif
    return m_network->post(request, body);
}

QNetworkReply *ApiClient::patch(const QString &path, const QJsonObject &body)
{
    return send("PATCH", path, QJsonDocument(body).toJson(QJsonDocument::Compact));
}

QNetworkReply *ApiClient::deleteResource(const QString &path)
{
    return m_network->deleteResource(makeRequest(endpoint(path)));
}

bool ApiClient::isSuccess(QNetworkReply *reply)
{
    if (!reply || reply->error() != QNetworkReply::NoError)
        return false;
    const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (!status.isValid())
        return true;
    const int code = status.toInt();
    return code >= 200 && code < 300;
}

QString ApiClient::errorMessage(QNetworkReply *reply)
{
    if (!reply)
        return QStringLiteral("Неизвестная ошибка сети");

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray payload = reply->readAll();
    QString message;

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error == QJsonParseError::NoError && document.isObject()) {
        const QJsonObject object = document.object();
        const char *keys[] = {"detail", "error", "message"};
        for (const char *key : keys) {
            const QJsonValue value = object.value(QLatin1String(key));
            if (value.isString()) {
                message = value.toString();
                break;
            }
            if (value.isObject()) {
                const QString nested = value.toObject().value(QStringLiteral("message")).toString();
                if (!nested.isEmpty()) {
                    message = nested;
                    break;
                }
            }
            if (value.isArray() && key == QLatin1String("detail")) {
                const QJsonArray details = value.toArray();
                if (!details.isEmpty() && details.first().isObject()) {
                    const QString nested = details.first().toObject()
                                               .value(QStringLiteral("msg")).toString();
                    if (!nested.isEmpty()) {
                        message = nested;
                        break;
                    }
                }
            }
        }
    }

    if (message.isEmpty()) {
        const QString candidate = QString::fromUtf8(payload).trimmed();
        if (!candidate.isEmpty() && candidate.size() <= 300
            && !candidate.startsWith(QLatin1Char('<'))) {
            message = candidate;
        }
    }
    if (message.isEmpty())
        message = reply->errorString();
    if (status >= 400)
        return QStringLiteral("%1 (HTTP %2)").arg(message).arg(status);
    return message;
}

QNetworkReply *ApiClient::send(const QByteArray &verb, const QString &path, const QByteArray &body)
{
    const QNetworkRequest request = makeRequest(endpoint(path));
    if (verb == QByteArrayLiteral("POST"))
        return m_network->post(request, body);
    return m_network->sendCustomRequest(request, verb, body);
}

QUrl ApiClient::endpoint(const QString &path) const
{
    QString base = m_baseUrl.trimmed();
    while (base.endsWith(QLatin1Char('/')))
        base.chop(1);
    QString suffix = path;
    while (suffix.startsWith(QLatin1Char('/')))
        suffix.remove(0, 1);
    return QUrl(base + QLatin1Char('/') + suffix);
}

QNetworkRequest ApiClient::makeRequest(const QUrl &url) const
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", "smartWH-desktop/0.2");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setTransferTimeout(20000);
#endif
    return request;
}

void ApiClient::startHealthMonitoring(int intervalMs)
{
    if (m_healthTimer.isActive())
        return;
    m_healthTimer.setInterval(intervalMs);
    resetHealthMonitor();
}

void ApiClient::resetHealthMonitor()
{
    if (m_healthReply) {
        QNetworkReply *previous = m_healthReply;
        m_healthReply = nullptr;
        previous->abort();
    }
    m_healthStatus = ConnectionStatus::Checking;
    emit connectionStateChanged(m_healthStatus);
    m_healthTimer.start();
    checkHealth();
}

void ApiClient::checkHealth()
{
    if (m_healthReply)
        return;

    QNetworkRequest request = makeRequest(endpoint(QStringLiteral("health")));
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    QNetworkReply *reply = m_network->get(request);
    m_healthReply = reply;
    QTimer::singleShot(3000, reply, [reply] {
        if (reply->isRunning())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply != m_healthReply)
            return;
        m_healthReply = nullptr;
        bool healthy = false;
        if (isSuccess(reply)) {
            const QJsonObject health = QJsonDocument::fromJson(reply->readAll()).object();
            healthy = health.value(QStringLiteral("ok")).toBool()
                && health.value(QStringLiteral("service")).toString() == QStringLiteral("wms");
        }
        const auto status = healthy ? ConnectionStatus::Online : ConnectionStatus::Offline;
        if (status != m_healthStatus) {
            m_healthStatus = status;
            emit connectionStateChanged(status);
        }
    });
}
