#include "themetransition.h"
#include "theme.h"

#include <QEvent>
#include <QPainter>

ThemeTransition::ThemeTransition(QWidget *window)
    : QWidget(window)
    , m_fade(this)
{
    setObjectName(QStringLiteral("ThemeTransition"));
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    hide();
    window->installEventFilter(this);

    m_fade.setDuration(180);
    m_fade.setStartValue(1.0);
    m_fade.setEndValue(0.0);
    connect(&m_fade, &QVariantAnimation::valueChanged, this, [this] { update(); });
    connect(&m_fade, &QVariantAnimation::finished, this, &ThemeTransition::finish);
    connect(&Theme::instance(), &Theme::motionPreferenceChanged, this, [this](bool reduced) {
        if (reduced)
            finish();
    });
}

void ThemeTransition::toggleTheme()
{
    auto &theme = Theme::instance();
    QWidget *host = parentWidget();
    if (theme.reducedMotion() || !host->isVisible()) {
        finish();
        theme.toggle();
        return;
    }

    // grab() includes the current blend on a second click and preserves the screen DPR.
    const QSize sizeBefore = host->size();
    QPixmap frame = host->grab();
    m_fade.stop();
    theme.toggle();
    if (frame.isNull() || sizeBefore != host->size()
        || !qFuzzyCompare(frame.devicePixelRatio(), host->devicePixelRatioF())) {
        finish();
        return;
    }
    m_snapshot.swap(frame);
    setGeometry(host->rect());
    show();
    raise();
    m_fade.start();
}

bool ThemeTransition::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget() && !m_snapshot.isNull()) {
        switch (event->type()) {
        case QEvent::Resize:
        case QEvent::Hide:
        case QEvent::ScreenChangeInternal:
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        case QEvent::DevicePixelRatioChange:
#endif
            finish();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ThemeTransition::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setOpacity(m_fade.currentValue().toReal());
    painter.drawPixmap(0, 0, m_snapshot);
}

void ThemeTransition::finish()
{
    m_fade.stop();
    hide();
    m_snapshot = QPixmap();
}
