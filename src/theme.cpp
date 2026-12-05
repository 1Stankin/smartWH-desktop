#include "theme.h"

#include <QApplication>
#include <QFile>
#include <QFontDatabase>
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
        return dark ? QColor(QStringLiteral("#1E1E1E")) : QColor(QStringLiteral("#FFFFFF"));
    case Role::Sidebar:
        return dark ? QColor(QStringLiteral("#2A2A2A")) : QColor(QStringLiteral("#F7F7F7"));
    case Role::Card:
        return dark ? QColor(QStringLiteral("#2A2A2A")) : QColor(QStringLiteral("#FFFFFF"));
    case Role::CardAlt:
        return dark ? QColor(QStringLiteral("#333333")) : QColor(QStringLiteral("#F7F7F7"));
    case Role::Text:
        return dark ? QColor(QStringLiteral("#EAEAEA")) : QColor(QStringLiteral("#1F1F1F"));
    case Role::Muted:
        return dark ? QColor(QStringLiteral("#B0B0B0")) : QColor(QStringLiteral("#666666"));
    case Role::Border:
        return dark ? QColor(QStringLiteral("#3A3A3A")) : QColor(QStringLiteral("#E6E6E6"));
    case Role::Accent:
        return dark ? QColor(QStringLiteral("#F6D000")) : QColor(QStringLiteral("#C62828"));
    case Role::AccentHover:
        return dark ? QColor(QStringLiteral("#E0BE00")) : QColor(QStringLiteral("#B71C1C"));
    case Role::AccentSoft:
        return dark ? QColor(QStringLiteral("#3A3410")) : QColor(QStringLiteral("#FDECEC"));
    case Role::AccentText:
        return dark ? QColor(QStringLiteral("#1F1F1F")) : QColor(QStringLiteral("#FFFFFF"));
    case Role::BrandYellow:
        return QColor(QStringLiteral("#F6D000"));
    case Role::Success:
        return QColor(QStringLiteral("#4CAF50"));
    case Role::Warning:
        return QColor(QStringLiteral("#F9A825"));
    case Role::Danger:
        return QColor(QStringLiteral("#D32F2F"));
    case Role::Info:
        return QColor(QStringLiteral("#2196F3"));
    case Role::Gray:
        return QColor(QStringLiteral("#9E9E9E"));
    case Role::MapEmpty:
        return dark ? QColor(QStringLiteral("#2A2A2A")) : QColor(QStringLiteral("#F7F7F7"));
    case Role::MapFilled:
        return dark ? QColor(QStringLiteral("#333333")) : QColor(QStringLiteral("#FFF8D6"));
    case Role::MapBorder:
        return dark ? QColor(QStringLiteral("#3A3A3A")) : QColor(QStringLiteral("#E6E6E6"));
    case Role::MapText:
        return dark ? QColor(QStringLiteral("#EAEAEA")) : QColor(QStringLiteral("#1F1F1F"));
    }
    return {};
}

QIcon Theme::logoIcon() const
{
    return QIcon(isDark() ? QStringLiteral(":/assets/logo-dark.svg")
                          : QStringLiteral(":/assets/logo-light.svg"));
}

namespace {

template <typename Paint>
QIcon paintedIcon(int logicalSize, Paint paint)
{
    QIcon icon;
    for (int scale : {1, 2, 3}) {
        QPixmap pixmap(logicalSize * scale, logicalSize * scale);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setWindow(0, 0, 36, 36);
        paint(painter);
        painter.end();
        icon.addPixmap(pixmap);
        icon.addPixmap(pixmap, QIcon::Selected);
    }
    return icon;
}

}

QIcon Theme::toggleIcon() const
{
    const QColor ink = color(Role::Text);
    return paintedIcon(20, [&](QPainter &painter) {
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
    });
}

QIcon Theme::sidebarIcon(bool collapsed) const
{
    return paintedIcon(20, [&](QPainter &painter) {
        painter.setPen(QPen(color(Role::Text), 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        if (collapsed) {
            painter.translate(36, 0);
            painter.scale(-1, 1);
        }
        QPainterPath chevron;
        chevron.moveTo(21.5, 9.5);
        chevron.lineTo(13.0, 18.0);
        chevron.lineTo(21.5, 26.5);
        painter.drawPath(chevron);
    });
}

QIcon Theme::lineIcon(int kind, const QColor &color)
{
    return paintedIcon(18, [&](QPainter &painter) {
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
    });
}

void Theme::installFonts()
{
    const int onestId = QFontDatabase::addApplicationFont(
        QStringLiteral(":/assets/Onest-Regular.ttf"));
    if (onestId >= 0) {
        const QStringList families = QFontDatabase::applicationFontFamilies(onestId);
        if (!families.isEmpty()) {
            QFont font(families.first());
            font.setPointSize(10);
            qApp->setFont(font);
        }
    }
    QFontDatabase::addApplicationFont(QStringLiteral(":/assets/IBMPlexMono-Regular.ttf"));
}

QFont Theme::monoFont()
{
    QFont font(QStringLiteral("IBM Plex Mono"));
    font.setPointSizeF(QApplication::font().pointSizeF());
    font.setStyleHint(QFont::Monospace);
    return font;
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
