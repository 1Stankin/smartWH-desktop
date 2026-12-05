#include "theme.h"

#include <QApplication>
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QSettings>

#include <cmath>

Theme &Theme::instance()
{
    static Theme theme;
    return theme;
}

Theme::Theme(QObject *parent)
    : QObject(parent)
{
    loadMode();
}

void Theme::setMode(Mode mode)
{
    if (m_mode == mode)
        return;
    m_mode = mode;
    saveMode();
    apply();
    emit changed();
}

void Theme::toggle()
{
    setMode(isDark() ? Mode::Light : Mode::Dark);
}

void Theme::apply()
{
    const QString path = isDark() ? QStringLiteral(":/res/dark.qss")
                                  : QStringLiteral(":/res/light.qss");
    QFile file(path);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text))
        qApp->setStyleSheet(QString::fromUtf8(file.readAll()));
}

QColor Theme::color(Role role) const
{
    const bool dark = isDark();
    switch (role) {
    case Role::Background:
        return dark ? QColor(QStringLiteral("#121419")) : QColor(QStringLiteral("#F6F1E7"));
    case Role::Sidebar:
        return dark ? QColor(QStringLiteral("#0E1014")) : QColor(QStringLiteral("#FFFCF5"));
    case Role::Card:
        return dark ? QColor(QStringLiteral("#1B1F27")) : QColor(QStringLiteral("#FFFFFF"));
    case Role::CardAlt:
        return dark ? QColor(QStringLiteral("#222731")) : QColor(QStringLiteral("#FBF7EF"));
    case Role::Text:
        return dark ? QColor(QStringLiteral("#F3F4F6")) : QColor(QStringLiteral("#20232B"));
    case Role::Muted:
        return dark ? QColor(QStringLiteral("#9AA1AE")) : QColor(QStringLiteral("#7A7F8C"));
    case Role::Border:
        return dark ? QColor(QStringLiteral("#2A2F3A")) : QColor(QStringLiteral("#E9E0D1"));
    case Role::Accent:
        return QColor(QStringLiteral("#FFD84D"));
    case Role::AccentHover:
        return QColor(QStringLiteral("#FFCE2E"));
    case Role::AccentSoft:
        return dark ? QColor(QStringLiteral("#3A3218")) : QColor(QStringLiteral("#FFF3C9"));
    case Role::AccentText:
        return QColor(QStringLiteral("#20232B"));
    case Role::Success:
        return dark ? QColor(QStringLiteral("#5BD68A")) : QColor(QStringLiteral("#2E8B57"));
    case Role::Warning:
        return dark ? QColor(QStringLiteral("#FFD166")) : QColor(QStringLiteral("#A77400"));
    case Role::Danger:
        return dark ? QColor(QStringLiteral("#FF7A7A")) : QColor(QStringLiteral("#C93C3C"));
    case Role::MapEmpty:
        return dark ? QColor(QStringLiteral("#1D222B")) : QColor(QStringLiteral("#FFFDF7"));
    case Role::MapFilled:
        return dark ? QColor(QStringLiteral("#3A3218")) : QColor(QStringLiteral("#FFF0B8"));
    case Role::MapBorder:
        return dark ? QColor(QStringLiteral("#343A46")) : QColor(QStringLiteral("#E7DDCB"));
    case Role::MapText:
        return dark ? QColor(QStringLiteral("#E6E8EC")) : QColor(QStringLiteral("#343844"));
    }
    return {};
}

QIcon Theme::toggleIcon() const
{
    const int size = 36;
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor ink = color(Role::Text);

    if (isDark()) {
        QPen pen(ink, 1.8, Qt::SolidLine, Qt::RoundCap);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(18, 18), 4.6, 4.6);
        for (int i = 0; i < 8; ++i) {
            const double angle = i * 3.14159265358979323846 / 4.0;
            const QPointF from(18 + std::cos(angle) * 8.0, 18 + std::sin(angle) * 8.0);
            const QPointF to(18 + std::cos(angle) * 11.0, 18 + std::sin(angle) * 11.0);
            painter.drawLine(from, to);
        }
    } else {
        QPainterPath outer;
        outer.addEllipse(QRectF(9.5, 9.5, 16, 16));
        QPainterPath inner;
        inner.addEllipse(QRectF(15, 6.5, 16, 16));
        painter.setPen(Qt::NoPen);
        painter.setBrush(ink);
        painter.drawPath(outer.subtracted(inner));
    }

    return QIcon(pixmap);
}


QIcon Theme::lineIcon(int kind, const QColor &color)
{
    const int size = 36;
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(2.0, 2.0);
    QPen pen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    if (kind == 0) {
        QPainterPath roof;
        roof.moveTo(2.5, 9.0);
        roof.lineTo(9.0, 2.8);
        roof.lineTo(15.5, 9.0);
        painter.drawPath(roof);
        painter.drawRoundedRect(QRectF(5.0, 8.5, 8.0, 7.0), 1.3, 1.3);
        painter.drawLine(QPointF(9.0, 15.5), QPointF(9.0, 11.0));
    } else if (kind == 1) {
        painter.drawRoundedRect(QRectF(2.5, 4, 13, 11), 2, 2);
        painter.drawLine(QPointF(5.5, 7.5), QPointF(12.5, 7.5));
        painter.drawLine(QPointF(5.5, 10.5), QPointF(10.5, 10.5));
    } else if (kind == 2) {
        painter.drawRoundedRect(QRectF(2.5, 2.5, 5, 5), 1, 1);
        painter.drawRoundedRect(QRectF(10.5, 2.5, 5, 5), 1, 1);
        painter.drawRoundedRect(QRectF(2.5, 10.5, 5, 5), 1, 1);
        painter.drawRoundedRect(QRectF(10.5, 10.5, 5, 5), 1, 1);
    } else if (kind == 3) {
        painter.drawRoundedRect(QRectF(3.5, 4, 11, 11), 2, 2);
        painter.drawLine(QPointF(6.5, 2.5), QPointF(11.5, 2.5));
        painter.drawLine(QPointF(6.0, 8.0), QPointF(7.6, 9.6));
        painter.drawLine(QPointF(7.6, 9.6), QPointF(10.6, 6.6));
    } else if (kind == 4) {
        painter.drawLine(QPointF(3, 4), QPointF(15, 4));
        painter.drawLine(QPointF(3, 9), QPointF(15, 9));
        painter.drawLine(QPointF(3, 14), QPointF(11, 14));
        painter.setBrush(color);
        painter.drawEllipse(QPointF(1.8, 4), 0.9, 0.9);
        painter.drawEllipse(QPointF(1.8, 9), 0.9, 0.9);
        painter.drawEllipse(QPointF(1.8, 14), 0.9, 0.9);
    } else {
        painter.drawLine(QPointF(3, 4.5), QPointF(15, 4.5));
        painter.drawLine(QPointF(3, 9), QPointF(15, 9));
        painter.drawLine(QPointF(3, 13.5), QPointF(15, 13.5));
        painter.setBrush(Theme::instance().color(Theme::Role::Card));
        painter.drawEllipse(QPointF(6.5, 4.5), 1.8, 1.8);
        painter.drawEllipse(QPointF(11.5, 9), 1.8, 1.8);
        painter.drawEllipse(QPointF(7.5, 13.5), 1.8, 1.8);
    }
    return QIcon(pixmap);
}

void Theme::loadMode()
{
    QSettings settings;
    const QString value = settings.value(QStringLiteral("ui/theme"),
                                         QStringLiteral("light")).toString();
    m_mode = value == QStringLiteral("dark") ? Mode::Dark : Mode::Light;
}

void Theme::saveMode() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("ui/theme"),
                      isDark() ? QStringLiteral("dark") : QStringLiteral("light"));
    settings.sync();
}
