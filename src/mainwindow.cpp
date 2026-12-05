#include "mainwindow.h"
#include "theme.h"
#include "themetransition.h"
#include "ui_mainwindow.h"

#include <QApplication>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSettings>
#include <QVariantAnimation>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>

namespace {

constexpr int CompactSidebarBreakpoint = 1120;
constexpr int RestoreSidebarBreakpoint = 1160;
constexpr int SidebarAnimationMs = 160;
constexpr int CompactSidebarWidth = 72;
constexpr int ExpandedSidebarWidth = 244;

class NavigationDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        if (!option.widget || !option.widget->property("compact").toBool()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        QStyleOptionViewItem item(option);
        initStyleOption(&item, index);
        const QIcon icon = item.icon;
        item.icon = {};
        option.widget->style()->drawControl(QStyle::CE_ItemViewItem, &item, painter, option.widget);
        const QRect rect = QStyle::alignedRect(option.direction, Qt::AlignCenter,
                                               option.decorationSize, option.rect);
        icon.paint(painter, rect);
    }
};

}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    Ui::MainWindow ui;
    ui.setupUi(this);
    m_navigation = ui.Navigation;
    m_navigation->setItemDelegate(new NavigationDelegate(m_navigation));
    m_stack = ui.Content;
    m_contentArea = ui.contentArea;
    m_topBarLayout = ui.topBarLayout;
    m_topBarMargins = m_topBarLayout->contentsMargins();
    m_connection = ui.ConnectionPill;
    m_connectionText = ui.ConnectionText;
    m_search = ui.GlobalSearch;
    m_themeButton = ui.ThemeButton;
    m_settingsButton = ui.settingsButton;
    m_sidebarToggle = ui.SidebarToggle;
    m_sidebar = ui.Sidebar;
    m_sidebarLayout = ui.sidebarLayout;
    m_logo = ui.BrandLogo;
    m_brandTitle = ui.BrandTitle;

    m_statusMessage = new QLabel(this);
    m_statusMessage->setObjectName(QStringLiteral("StatusMessage"));
    m_statusMessage->setTextFormat(Qt::PlainText);
    m_statusMessage->setWordWrap(true);
    m_statusMessage->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_statusMessage->hide();
    m_statusOpacity = new QGraphicsOpacityEffect(m_statusMessage);
    m_statusOpacity->setOpacity(0.0);
    m_statusMessage->setGraphicsEffect(m_statusOpacity);
    m_statusFade = new QPropertyAnimation(m_statusOpacity, "opacity", m_statusMessage);
    connect(m_statusFade, &QPropertyAnimation::finished, this, [this] {
        finishStatusFade(m_statusFade->endValue().toReal() > 0);
    });
    connect(&Theme::instance(), &Theme::motionPreferenceChanged, this, [this](bool reduced) {
        if (reduced && m_statusFade->state() == QAbstractAnimation::Running) {
            m_statusFade->stop();
            finishStatusFade(m_statusFade->endValue().toReal() > 0);
        }
    });
    m_statusTimeout = new QTimer(m_statusMessage);
    m_statusTimeout->setSingleShot(true);
    connect(m_statusTimeout, &QTimer::timeout, this, [this] { fadeStatusMessage(false); });

    connect(ui.refreshPageButton, &QPushButton::clicked, this, [this] {
        if (auto *scroll = qobject_cast<QScrollArea *>(m_stack->currentWidget()))
            emit refreshRequested(scroll->widget());
    });
    connect(m_settingsButton, &QPushButton::clicked, this, &MainWindow::settingsRequested);
    m_sidebarAnimation = new QVariantAnimation(this);
    m_sidebarAnimation->setObjectName(QStringLiteral("SidebarWidthAnimation"));
    m_sidebarAnimation->setDuration(SidebarAnimationMs);
    m_sidebarAnimation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_sidebarAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &width) {
        m_sidebar->setFixedWidth(width.toInt());
        if (!centralWidget()->layout()->isEnabled())
            positionSlidingSidebar();
    });
    connect(m_sidebarAnimation, &QVariantAnimation::finished, this, [this] {
        finishSidebarPageTransition();
        styleSidebar(m_sidebarCompact);
    });
    connect(&Theme::instance(), &Theme::motionPreferenceChanged, this, [this](bool reduced) {
        if (reduced && m_sidebarAnimation->state() == QAbstractAnimation::Running)
            setSidebarCompact(m_sidebarCompact, false);
    });
    connect(m_sidebarToggle, &QPushButton::clicked, this, [this] {
        if (m_sidebarForcedCompact)
            return;
        m_sidebarExpandedPreference = !m_sidebarExpandedPreference;
        QSettings().setValue(QStringLiteral("ui/sidebarExpanded"), m_sidebarExpandedPreference);
        setSidebarCompact(!m_sidebarExpandedPreference, true);
    });
    connect(m_stack, &QStackedWidget::currentChanged, this, [this] {
        if (m_sidebarAnimation->state() == QAbstractAnimation::Running)
            setSidebarCompact(m_sidebarCompact, false);
    });
    connect(m_navigation, &QListWidget::currentRowChanged,
            m_stack, &QStackedWidget::setCurrentIndex);
    connect(m_navigation, &QListWidget::currentRowChanged, this, [this](int row) {
        updateThemeButton();
        emit currentPageChanged(row);
        for (int i = 0; i < m_navigation->count(); ++i) {
            QListWidgetItem *item = m_navigation->item(i);
            const bool selected = i == m_navigation->currentRow();
            item->setIcon(Theme::lineIcon(i, Theme::instance().color(
                selected ? Theme::Role::Accent : Theme::Role::Muted)));
        }
    });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        emit globalSearchRequested(m_search->text().trimmed());
    });
    auto *themeTransition = new ThemeTransition(this);
    connect(m_themeButton, &QPushButton::clicked, themeTransition, &ThemeTransition::toggleTheme);
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        updateThemeButton();
        updateLogo();
        for (int i = 0; i < m_navigation->count(); ++i) {
            QListWidgetItem *item = m_navigation->item(i);
            const bool selected = i == m_navigation->currentRow();
            item->setIcon(Theme::lineIcon(i, Theme::instance().color(
                selected ? Theme::Role::Accent : Theme::Role::Muted)));
        }
    });

    updateThemeButton();
    updateLogo();
    m_sidebarExpandedPreference = QSettings().value(QStringLiteral("ui/sidebarExpanded"), true).toBool();
    m_sidebarForcedCompact = width() < CompactSidebarBreakpoint;
    m_sidebarToggle->setVisible(!m_sidebarForcedCompact);
    setSidebarCompact(m_sidebarForcedCompact || !m_sidebarExpandedPreference, false);
}

void MainWindow::addPage(const QString &title, QWidget *page)
{
    auto *item = new QListWidgetItem(m_navigation->property("compact").toBool() ? QString() : title, m_navigation);
    item->setData(Qt::AccessibleTextRole, title);
    item->setToolTip(title);
    item->setSizeHint(QSize(0, 46));
    const int index = m_navigation->count() - 1;
    item->setIcon(Theme::lineIcon(index, Theme::instance().color(
        index == m_navigation->currentRow() ? Theme::Role::Accent : Theme::Role::Muted)));
    auto *scrollArea = new QScrollArea;
    scrollArea->setAccessibleName(title);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidgetResizable(true);
    scrollArea->setWidget(page);
    m_stack->addWidget(scrollArea);
    if (m_navigation->count() == 1)
        m_navigation->setCurrentRow(0);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_sidebarAnimation) {
        updateSidebarForWidth(event->size().width());
        if (!centralWidget()->layout()->isEnabled())
            positionSlidingSidebar();
    }
    if (m_statusMessage && m_statusMessage->isVisible())
        positionStatusMessage();
}

void MainWindow::updateSidebarForWidth(int width)
{
    const int threshold = isVisible() && m_sidebarForcedCompact
        ? RestoreSidebarBreakpoint : CompactSidebarBreakpoint;
    const bool forced = width < threshold;
    if (forced == m_sidebarForcedCompact)
        return;

    m_sidebarForcedCompact = forced;
    m_sidebarToggle->setVisible(!forced);
    setSidebarCompact(forced || !m_sidebarExpandedPreference, isVisible());
}

void MainWindow::setSidebarCompact(bool compact, bool animate)
{
    const bool changed = compact != m_sidebarCompact;
    m_sidebarCompact = compact;
    const int target = compact ? CompactSidebarWidth : ExpandedSidebarWidth;

    const QString action = compact ? tr("Развернуть боковую панель")
                                   : tr("Свернуть боковую панель");
    const QKeySequence shortcut(Qt::CTRL | Qt::Key_B);
    m_sidebarToggle->setIcon(Theme::instance().sidebarIcon(compact));
    m_sidebarToggle->setShortcut(m_sidebarForcedCompact ? QKeySequence() : shortcut);
    m_sidebarToggle->setAccessibleName(action);
    m_sidebarToggle->setToolTip(
        tr("%1 (%2)").arg(action, shortcut.toString(QKeySequence::NativeText)));

    if (!animate || Theme::instance().reducedMotion() || m_sidebar->width() == target) {
        m_sidebarAnimation->stop();
        m_sidebar->setFixedWidth(target);
        finishSidebarPageTransition();
        styleSidebar(compact);
        return;
    }
    if (!changed && m_sidebarAnimation->state() == QAbstractAnimation::Running)
        return;

    m_sidebarAnimation->stop();
    if (centralWidget()->layout()->isEnabled()) {
        // Lay out the workspace once, then reveal it behind the sliding sidebar.
        centralWidget()->layout()->setEnabled(false);
        m_sidebar->raise();
        positionSlidingSidebar();
    }
    if (compact)
        styleSidebar(true);
    m_sidebarAnimation->setStartValue(m_sidebar->width());
    m_sidebarAnimation->setEndValue(target);
    m_sidebarAnimation->start();
}

void MainWindow::positionSlidingSidebar()
{
    const QRect bounds = centralWidget()->rect();
    const int width = m_sidebar->width();
    m_contentArea->setGeometry(QStyle::visualRect(layoutDirection(), bounds,
        QRect(CompactSidebarWidth, 0, bounds.width() - CompactSidebarWidth, bounds.height())));
    m_sidebar->setGeometry(QStyle::visualRect(layoutDirection(), bounds,
        QRect(0, 0, width, bounds.height())));

    // Keep the search and menu controls visible and clickable along the moving edge.
    auto margins = m_topBarMargins;
    if (layoutDirection() == Qt::RightToLeft)
        margins.setRight(margins.right() + width - CompactSidebarWidth);
    else
        margins.setLeft(margins.left() + width - CompactSidebarWidth);
    m_topBarLayout->setContentsMargins(margins);
}

void MainWindow::finishSidebarPageTransition()
{
    auto *layout = centralWidget()->layout();
    if (layout->isEnabled())
        return;
    m_topBarLayout->setContentsMargins(m_topBarMargins);
    layout->setEnabled(true);
    layout->invalidate();
    layout->activate();
}

void MainWindow::styleSidebar(bool compact)
{
    if (m_navigation->property("compact").isValid()
        && m_navigation->property("compact").toBool() == compact)
        return;
    const int horizontalMargin = compact ? 10 : 16;
    m_sidebarLayout->setContentsMargins(horizontalMargin, 22, horizontalMargin, 16);
    m_brandTitle->setVisible(!compact);
    m_navigation->setProperty("compact", compact);
    m_navigation->style()->unpolish(m_navigation);
    m_navigation->style()->polish(m_navigation);
    m_navigation->viewport()->update();
    m_settingsButton->setText(compact ? QString() : m_settingsButton->accessibleName());
    m_settingsButton->setProperty("compact", compact);
    m_settingsButton->style()->unpolish(m_settingsButton);
    m_settingsButton->style()->polish(m_settingsButton);
    m_settingsButton->update();

    for (int i = 0; i < m_navigation->count(); ++i) {
        QListWidgetItem *item = m_navigation->item(i);
        item->setText(compact ? QString() : item->data(Qt::AccessibleTextRole).toString());
    }
}

void MainWindow::setCurrentPage(int index)
{
    if (index >= 0 && index < m_stack->count())
        m_navigation->setCurrentRow(index);
}

void MainWindow::setServerAddress(const QString &address)
{
    m_connection->setToolTip(address);
}

void MainWindow::setConnectionState(ConnectionStatus status)
{
    const QString state = connectionStatusProperty(status);
    if (m_connection->property("state").toString() == state)
        return;

    m_connectionText->setText(connectionStatusText(status));
    m_connection->setProperty("state", state);
    auto widgets = m_connection->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    widgets.prepend(m_connection);
    for (QWidget *widget : widgets) {
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
        widget->update();
    }
}

void MainWindow::showStatusMessage(const QString &message, int timeout)
{
    m_statusTimeout->stop();
    m_statusDuration = timeout;
    if (!message.isEmpty()) {
        m_statusMessage->setText(message);
        positionStatusMessage();
        m_statusMessage->show();
        m_statusMessage->raise();
    }
    fadeStatusMessage(!message.isEmpty());
}

void MainWindow::fadeStatusMessage(bool visible)
{
    const qreal target = visible ? 1.0 : 0.0;
    if (m_statusFade->state() == QAbstractAnimation::Running
        && m_statusFade->endValue().toReal() == target)
        return;

    m_statusFade->stop();
    const qreal current = m_statusOpacity->opacity();
    if (current == target || Theme::instance().reducedMotion()) {
        finishStatusFade(visible);
        return;
    }
    m_statusFade->setStartValue(current);
    m_statusFade->setEndValue(target);
    m_statusFade->setDuration(visible ? 100 : 120);
    m_statusFade->start();
}

void MainWindow::finishStatusFade(bool visible)
{
    m_statusOpacity->setOpacity(visible ? 1.0 : 0.0);
    if (!visible)
        m_statusMessage->hide();
    else if (m_statusDuration > 0)
        m_statusTimeout->start(m_statusDuration);
}

void MainWindow::positionStatusMessage()
{
    constexpr int margin = 16;
    m_statusMessage->setMaximumWidth(qBound(1, width() - 2 * margin, 520));
    m_statusMessage->adjustSize();
    m_statusMessage->move(width() - margin - m_statusMessage->width(),
                          height() - margin - m_statusMessage->height());
}

void MainWindow::updateThemeButton()
{
    if (m_sidebarToggle)
        m_sidebarToggle->setIcon(Theme::instance().sidebarIcon(m_sidebarCompact));
    if (m_themeButton)
        m_themeButton->setIcon(Theme::instance().toggleIcon());
    if (m_settingsButton)
        m_settingsButton->setIcon(Theme::lineIcon(5, Theme::instance().color(Theme::Role::Muted)));
}

void MainWindow::updateLogo()
{
    if (!m_logo)
        return;
    const QIcon icon = Theme::instance().logoIcon();
    if (icon.isNull()) {
        m_logo->setText(QStringLiteral("SW"));
        return;
    }
    m_logo->setText({});
    m_logo->setPixmap(icon.pixmap(42, 42));
#ifndef Q_OS_WIN
    setWindowIcon(icon);
    QApplication::setWindowIcon(icon);
#endif
}
