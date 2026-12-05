#include "mainwindow.h"
#include "theme.h"
#include "ui_mainwindow.h"

#include <QApplication>
#include <QFrame>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>

namespace {

constexpr int CompactSidebarBreakpoint = 1120;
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

    statusBar()->showMessage(tr("Готово"));
    connect(ui.refreshPageButton, &QPushButton::clicked, this, [this] {
        if (auto *scroll = qobject_cast<QScrollArea *>(m_stack->currentWidget()))
            emit refreshRequested(scroll->widget());
    });
    connect(m_settingsButton, &QPushButton::clicked, this, &MainWindow::settingsRequested);
    connect(m_sidebarToggle, &QPushButton::clicked, this, [this] {
        m_sidebarManuallySet = true;
        setSidebarCompact(!m_sidebarCompact);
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
    connect(m_themeButton, &QPushButton::clicked, this, [] {
        Theme::instance().toggle();
    });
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
    setSidebarCompact(width() < CompactSidebarBreakpoint);
}

void MainWindow::addPage(const QString &title, QWidget *page)
{
    auto *item = new QListWidgetItem(m_sidebarCompact ? QString() : title, m_navigation);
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
    const bool compact = event->size().width() < CompactSidebarBreakpoint;
    if (m_sidebar && !m_sidebarManuallySet && compact != m_sidebarCompact)
        setSidebarCompact(compact);
}

void MainWindow::setSidebarCompact(bool compact)
{
    m_sidebarCompact = compact;
    m_sidebar->setFixedWidth(compact ? CompactSidebarWidth : ExpandedSidebarWidth);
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

    const QString action = compact ? tr("Развернуть боковую панель")
                                   : tr("Свернуть боковую панель");
    const QKeySequence shortcut(Qt::CTRL | Qt::Key_B);
    m_sidebarToggle->setIcon(Theme::instance().sidebarIcon(compact));
    m_sidebarToggle->setShortcut(shortcut);
    m_sidebarToggle->setAccessibleName(action);
    m_sidebarToggle->setToolTip(
        tr("%1 (%2)").arg(action, shortcut.toString(QKeySequence::NativeText)));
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
    statusBar()->showMessage(message, timeout);
    if (timeout > 0) {
        QTimer::singleShot(timeout, this, [this, message] {
            if (statusBar()->currentMessage() == message)
                statusBar()->clearMessage();
        });
    }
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
    setWindowIcon(icon);
    QApplication::setWindowIcon(icon);
}
