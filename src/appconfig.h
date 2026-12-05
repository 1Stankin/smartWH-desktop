#pragma once

#include <QObject>
#include <QString>

class AppConfig : public QObject
{
    Q_OBJECT

public:
    explicit AppConfig(QObject *parent = nullptr);

    QString baseUrl() const { return m_baseUrl; }
    void setBaseUrl(const QString &value);

    bool isValid() const;
    void save();

    static QString defaultBaseUrl();

signals:
    void changed();

private:
    void load();

    QString m_baseUrl;
};
