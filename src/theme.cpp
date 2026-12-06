#include "theme.h"

#include <QApplication>
#include <QDebug>
#include <QFile>
#include <QFontDatabase>
#include <QPainter>
#include <QProxyStyle>
#include <QPixmap>
#include <QSettings>


Theme &Theme::instance()
{
    static Theme theme;
    return theme;
}

Theme::Theme(QObject *parent)
    : QObject(parent)
{
    loadMode();
    m_reducedMotion = QSettings().value(QStringLiteral("ui/reducedMotion"), false).toBool();
}

void Theme::setReducedMotion(bool reduced)
{
    if (m_reducedMotion == reduced)
        return;
    m_reducedMotion = reduced;
    QSettings().setValue(QStringLiteral("ui/reducedMotion"), reduced);
    emit motionPreferenceChanged(reduced);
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
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QString stylesheet = QString::fromUtf8(file.readAll());
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Qt 5's stylesheet parser divides numeric weights by eight on its 0–99 scale.
    stylesheet.replace(QStringLiteral("font-weight: 600;"), QStringLiteral("font-weight: 504;"));
    stylesheet.replace(QStringLiteral("font-weight: 700;"), QStringLiteral("font-weight: 600;"));
    stylesheet.replace(QStringLiteral("font-weight: 800;"), QStringLiteral("font-weight: 648;"));
#endif
    qApp->setStyleSheet(stylesheet);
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

QIcon tintedIcon(const char *name, const QColor &ink, int size)
{
    const QIcon source(QStringLiteral(":/icons/%1.svg").arg(QString::fromLatin1(name)));
    QIcon result;
    for (int scale : {1, 2, 3, 4}) {
        QPixmap pixmap(size * scale, size * scale);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        source.paint(&painter, pixmap.rect());
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(pixmap.rect(), ink);
        painter.end();
        result.addPixmap(pixmap);
        result.addPixmap(pixmap, QIcon::Selected);
    }
    return result;
}

class WarehouseStyle final : public QProxyStyle
{
public:
    WarehouseStyle() : QProxyStyle(QStringLiteral("Fusion")) {}

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *returnData) const override
    {
        if (hint == SH_DialogButtonBox_ButtonsHaveIcons)
            return 0;
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }

    QIcon standardIcon(StandardPixmap id, const QStyleOption *option,
                       const QWidget *widget) const override
    {
        const auto &theme = Theme::instance();
        switch (id) {
        case SP_MessageBoxQuestion:    return tintedIcon("help-circle", theme.color(Theme::Role::Accent), 40);
        case SP_MessageBoxWarning:     return tintedIcon("alert-triangle", theme.color(Theme::Role::Warning), 40);
        case SP_MessageBoxCritical:    return tintedIcon("alert-circle", theme.color(Theme::Role::Danger), 40);
        case SP_MessageBoxInformation: return tintedIcon("info-circle", theme.color(Theme::Role::Info), 40);
        case SP_LineEditClearButton:   return tintedIcon("circle-x", theme.color(Theme::Role::Muted), 18);
        default:                       return QProxyStyle::standardIcon(id, option, widget);
        }
    }
};

}

void Theme::installStyle()
{
    QApplication::setStyle(new WarehouseStyle);
}

QIcon Theme::toggleIcon() const
{
    return tintedIcon(isDark() ? "sun" : "moon", color(Role::Text), 20);
}

QIcon Theme::sidebarIcon(bool collapsed) const
{
    return tintedIcon(collapsed ? "chevron-right" : "chevron-left", color(Role::Text), 20);
}

QIcon Theme::employeesIcon(bool selected) const
{
    return tintedIcon("user", color(selected ? Role::Accent : Role::Muted), 22);
}

QIcon Theme::deleteIcon() const
{
    return tintedIcon("trash", color(Role::Danger), 40);
}

QIcon Theme::lineIcon(int kind, const QColor &ink)
{
    static constexpr const char *names[] = {
        "home", "package", "layout-grid", "clipboard-check", "list-details", "adjustments-horizontal"
    };
    return tintedIcon(names[qBound(0, kind, 5)], ink, 22);
}

void Theme::installFonts()
{
    const QStringList faces = {
        QStringLiteral("Onest-Regular"), QStringLiteral("Onest-SemiBold"),
        QStringLiteral("Onest-Bold"), QStringLiteral("Onest-ExtraBold"),
        QStringLiteral("IBMPlexMono-Regular"), QStringLiteral("IBMPlexMono-SemiBold")
    };
    for (const QString &face : faces) {
        const QString path = QStringLiteral(":/assets/%1.ttf").arg(face);
        const int id = QFontDatabase::addApplicationFont(path);
        if (id < 0 || QFontDatabase::applicationFontFamilies(id).isEmpty())
            qWarning() << "Could not register bundled font" << path;
    }
    QFont uiFont(QStringLiteral("Onest"), 10);
#ifdef Q_OS_WIN
    // DirectWrite otherwise uses GDI-compatible or horizontally smoothed masks for small text.
    uiFont.setHintingPreference(QFont::PreferNoHinting);
    uiFont.setStyleStrategy(QFont::StyleStrategy(QFont::PreferAntialias | QFont::NoSubpixelAntialias));
#endif
    qApp->setFont(uiFont);
}

QFont Theme::monoFont()
{
    QFont font = QApplication::font();
    font.setFamily(QStringLiteral("IBM Plex Mono"));
    font.setStyleHint(QFont::Monospace, font.styleStrategy());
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
