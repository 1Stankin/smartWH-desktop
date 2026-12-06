#pragma once

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QObject>

class Theme : public QObject
{
    Q_OBJECT

public:
    enum class Mode { Light, Dark };
    enum class Role {
        Background,
        Sidebar,
        Card,
        CardAlt,
        Text,
        Muted,
        Border,
        Accent,
        AccentHover,
        AccentSoft,
        AccentText,
        BrandYellow,
        Success,
        Warning,
        Danger,
        Info,
        Gray,
        MapEmpty,
        MapFilled,
        MapBorder,
        MapText
    };

    static Theme &instance();

    Mode mode() const { return m_mode; }
    bool isDark() const { return m_mode == Mode::Dark; }

    bool reducedMotion() const { return m_reducedMotion; }
    void setReducedMotion(bool reduced);
    void setMode(Mode mode);
    void toggle();
    void apply();

    QColor color(Role role) const;
    QIcon toggleIcon() const;
    QIcon sidebarIcon(bool collapsed) const;
    QIcon employeesIcon(bool selected) const;
    QIcon deleteIcon() const;
    QIcon logoIcon() const;

    static void installStyle();
    static void installFonts();
    static QFont monoFont();

    static QIcon lineIcon(int kind, const QColor &color);

signals:
    void changed();
    void motionPreferenceChanged(bool reduced);

private:
    explicit Theme(QObject *parent = nullptr);

    void loadMode();
    void saveMode() const;

    Mode m_mode = Mode::Light;
    bool m_reducedMotion = false;
};
