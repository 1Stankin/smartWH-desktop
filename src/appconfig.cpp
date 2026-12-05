#include "appconfig.h"

#include <QSettings>
#include <QUrl>

AppConfig::AppConfig(QObject *parent)
    : QObject(parent)
{
    load();
}

QString AppConfig::defaultBaseUrl()
{
    return QStringLiteral("http://127.0.0.1:8000");
}

void AppConfig::setBaseUrl(const QString &value)
{
    m_baseUrl = value.trimmed();
}

bool AppConfig::isValid() const
{
    const QUrl url(m_baseUrl);
    const QString scheme = url.scheme().toLower();
    return url.isValid() && !url.host().isEmpty()
        && (scheme == QStringLiteral("http") || scheme == QStringLiteral("https"));
}

void AppConfig::save()
{
    while (m_baseUrl.endsWith(QLatin1Char('/')))
        m_baseUrl.chop(1);
    if (m_baseUrl.isEmpty())
        m_baseUrl = defaultBaseUrl();

    QSettings settings;
    settings.setValue(QStringLiteral("api/baseUrl"), m_baseUrl);
    settings.sync();
    emit changed();
}

void AppConfig::load()
{
    QSettings settings;
    m_baseUrl = settings.value(QStringLiteral("api/baseUrl"), defaultBaseUrl()).toString().trimmed();
    if (m_baseUrl == QStringLiteral("http://localhost:8080/api"))
        m_baseUrl = defaultBaseUrl();
    while (m_baseUrl.endsWith(QLatin1Char('/')))
        m_baseUrl.chop(1);
    if (m_baseUrl.isEmpty())
        m_baseUrl = defaultBaseUrl();
}
