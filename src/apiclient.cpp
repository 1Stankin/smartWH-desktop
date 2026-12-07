#include "apiclient.h"
#include "appconfig.h"

#include <limits>
#include <QHostAddress>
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
    m_expiryTimer.setSingleShot(true);
    m_expiryTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_expiryTimer, &QTimer::timeout, this, [this] {
        clearSession();
        emit sessionExpired();
    });
    connect(&m_healthTimer, &QTimer::timeout, this, &ApiClient::checkHealth);
    connect(m_config, &AppConfig::changed, this, [this] {
        if (m_baseUrl != m_config->baseUrl()) {
            m_baseUrl = m_config->baseUrl();
            invalidateWarehouseRequests();
            clearSession();
            emit serverChanged();
            if (m_healthTimer.isActive())
                resetHealthMonitor();
        }
    });
    connect(m_network, &QNetworkAccessManager::finished, this, [this](QNetworkReply *reply) {
        if (signedIn() && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 401
            && reply->request().rawHeader("Authorization") == "Bearer " + m_sessionToken) {
            clearSession();
            emit sessionExpired();
        }
    });
}

bool ApiClient::canSendCredentials() const
{
    const QUrl url(m_baseUrl);
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty()
        || url.hasFragment() || url.hasQuery())
        return false;
    if (url.scheme() == QStringLiteral("https"))
        return true;
    if (url.scheme() != QStringLiteral("http"))
        return false;
    if (!usesRemoteHttp())
        return true;
#ifdef SMARTWH_ALLOW_LAN_HTTP
    // Only accept literal RFC 1918 addresses. QUrl also normalizes abbreviated and octal IPv4.
    const QHostAddress ip(url.host());
    if (ip.protocol() != QAbstractSocket::IPv4Protocol
        || m_baseUrl.section(QLatin1Char('/'), 2, 2) != url.authority())
        return false;
    return ip.isInSubnet(QHostAddress(QStringLiteral("10.0.0.0")), 8)
        || ip.isInSubnet(QHostAddress(QStringLiteral("172.16.0.0")), 12)
        || ip.isInSubnet(QHostAddress(QStringLiteral("192.168.0.0")), 16);
#else
    return false;
#endif
}

bool ApiClient::usesRemoteHttp() const
{
    const QUrl url(m_baseUrl);
    return url.scheme() == QStringLiteral("http") && url.host() != QStringLiteral("localhost")
        && !QHostAddress(url.host()).isLoopback();
}

bool ApiClient::setSession(const QJsonObject &session)
{
    const QString token = session.value(QStringLiteral("token")).toString();
    const QString role = session.value(QStringLiteral("role")).toString();
    const QString name = session.value(QStringLiteral("name")).toString();
    const QString login = session.value(QStringLiteral("login")).toString().trimmed();
    const QDateTime expiry = QDateTime::fromString(session.value(QStringLiteral("expires_at")).toString(),
                                                   Qt::ISODate);
    const qint64 lifetime = QDateTime::currentDateTimeUtc().msecsTo(expiry);
    if (!canSendCredentials() || login.isEmpty() || !expiry.isValid()
        || lifetime <= 0 || lifetime > std::numeric_limits<int>::max()
        || token.trimmed().isEmpty() || name.trimmed().isEmpty()
        || (role != QStringLiteral("admin") && role != QStringLiteral("employee")))
        return false;
    m_sessionToken = token.toUtf8();
    m_login = login;
    m_expiry = expiry;
    m_expiryTimer.start(int(lifetime));
    m_role = role;
    m_accountName = name;
    emit sessionChanged();
    return true;
}

void ApiClient::clearSession()
{
    if (!signedIn())
        return;
    m_expiryTimer.stop();
    m_expiry = {};
    m_login.clear();
    m_sessionToken.clear();
    m_role.clear();
    m_accountName.clear();
    emit sessionChanged();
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

QString ApiClient::serverAddress() const
{
    return QUrl(m_baseUrl).toDisplayString(QUrl::RemoveUserInfo | QUrl::RemoveQuery | QUrl::RemoveFragment);
}

void ApiClient::invalidateWarehouseRequests()
{
    ++m_serverGeneration;
    m_warehouseToken.clear();
    m_snapshotTags.clear();
}

bool ApiClient::acceptWarehouse(const QString &token)
{
    if (m_warehouseToken.isEmpty() || m_warehouseToken == token) {
        m_warehouseToken = token;
        return true;
    }
    invalidateWarehouseRequests();
    emit warehouseChanged();
    return false;
}

QNetworkReply *ApiClient::getSnapshot(const QString &path)
{
    auto request = makeRequest(endpoint(path));
    const auto tag = m_snapshotTags.value(path);
    if (!tag.isEmpty())
        request.setRawHeader("If-None-Match", tag);
    return m_network->get(request);
}

void ApiClient::keepSnapshotTag(const QString &path, QNetworkReply *reply)
{
    m_snapshotTags.insert(path, reply->rawHeader("ETag"));
}

QNetworkReply *ApiClient::taskRequest(const QString &path, const QJsonObject &body,
                                      const QString &taskUid, bool deleting)
{
    auto request = makeRequest(endpoint(path));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    if (path == QStringLiteral("tasks"))
        request.setRawHeader("X-Warehouse-Token", m_warehouseToken.toUtf8());
    else
        request.setRawHeader("X-Task-Uid", taskUid.toLatin1());
    auto *reply = deleting ? m_network->deleteResource(request)
                           : m_network->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation = m_serverGeneration] {
        if (generation != m_serverGeneration ||
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 409)
            return;
        const auto error = QJsonDocument::fromJson(reply->peek(8192)).object();
        const QString code = error.value(QStringLiteral("code")).toString();
        if (code == QStringLiteral("stale_task") || code == QStringLiteral("stale_warehouse")) {
            invalidateWarehouseRequests();
            emit warehouseChanged();
        }
    });
    return reply;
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
    QNetworkRequest request = makeRequest(endpoint(path));
    if (path == QStringLiteral("/auth/login"))
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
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
    if (signedIn() && canSendCredentials())
        request.setRawHeader("Authorization", "Bearer " + m_sessionToken);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", "smartWH-desktop/0.2");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         signedIn() ? QNetworkRequest::SameOriginRedirectPolicy
                                    : QNetworkRequest::NoLessSafeRedirectPolicy);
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
