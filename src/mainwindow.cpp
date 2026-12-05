#include "mainwindow.h"
#include "theme.h"

#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QSize>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("Smart Warehouse — оператор склада"));
    resize(1380, 860);
    setMinimumSize(1120, 700);

    auto *central = new QWidget(this);
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *sidebar = new QFrame(central);
    sidebar->setObjectName(QStringLiteral("Sidebar"));
    sidebar->setFixedWidth(244);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(16, 22, 16, 16);
    sidebarLayout->setSpacing(10);

    auto *brandRow = new QHBoxLayout;
    brandRow->setSpacing(10);
    auto *logo = new QLabel(sidebar);
    logo->setObjectName(QStringLiteral("BrandLogo"));
    logo->setAlignment(Qt::AlignCenter);
    logo->setFixedSize(42, 42);
    m_logo = logo;
    auto *brandText = new QVBoxLayout;
    brandText->setSpacing(1);
    auto *brandTitle = new QLabel(tr("Smart Warehouse"), sidebar);
    brandTitle->setObjectName(QStringLiteral("BrandTitle"));
    auto *brandSubtitle = new QLabel(tr("WMS · склад №1"), sidebar);
    brandSubtitle->setObjectName(QStringLiteral("BrandSubtitle"));
    brandText->addWidget(brandTitle);
    brandText->addWidget(brandSubtitle);
    brandRow->addWidget(logo);
    brandRow->addLayout(brandText, 1);

    m_navigation = new QListWidget(sidebar);
    m_navigation->setObjectName(QStringLiteral("Navigation"));
    m_navigation->setFocusPolicy(Qt::NoFocus);
    m_navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_navigation->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_navigation->setSpacing(3);
    m_navigation->setIconSize(QSize(18, 18));

    auto *settingsButton = new QPushButton(tr("Настройки"), sidebar);
    settingsButton->setProperty("variant", QStringLiteral("sidebar"));
    settingsButton->setIconSize(QSize(18, 18));
    m_settingsButton = settingsButton;

    sidebarLayout->addLayout(brandRow);
    sidebarLayout->addSpacing(18);
    sidebarLayout->addWidget(m_navigation, 1);
    sidebarLayout->addWidget(settingsButton);

    auto *content = new QWidget(central);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    constexpr int topControlHeight = 40;
    constexpr int topBarInset = Theme::ContentInset;
    auto *topBar = new QFrame(content);
    topBar->setObjectName(QStringLiteral("TopBar"));
    topBar->setFixedHeight(topControlHeight + 2 * topBarInset);
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(topBarInset, topBarInset, topBarInset, topBarInset);
    topLayout->setSpacing(topBarInset);

    m_search = new QLineEdit(topBar);
    m_search->setObjectName(QStringLiteral("GlobalSearch"));
    m_search->setPlaceholderText(tr("Поиск товаров, SKU или штрихкода…"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedHeight(topControlHeight);
    m_search->setMaximumWidth(520);

    m_connection = new QFrame(topBar);
    m_connection->setObjectName(QStringLiteral("ConnectionPill"));
    m_connection->setProperty("state", QStringLiteral("pending"));
    m_connection->setFixedHeight(topControlHeight);
    m_connection->setMinimumWidth(160);
    m_connection->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    auto *connectionLayout = new QHBoxLayout(m_connection);
    connectionLayout->setContentsMargins(12, 0, 12, 0);
    connectionLayout->setSpacing(8);
    connectionLayout->setAlignment(Qt::AlignCenter);
    auto *connectionDot = new QLabel(m_connection);
    connectionDot->setObjectName(QStringLiteral("ConnectionDot"));
    connectionDot->setFixedSize(8, 8);
    m_connectionText = new QLabel(tr("Подключение…"), m_connection);
    m_connectionText->setObjectName(QStringLiteral("ConnectionText"));
    connectionLayout->addWidget(connectionDot);
    connectionLayout->addWidget(m_connectionText);

    m_themeButton = new QPushButton(topBar);
    m_themeButton->setObjectName(QStringLiteral("ThemeButton"));
    m_themeButton->setProperty("variant", QStringLiteral("secondary"));
    m_themeButton->setFixedSize(topControlHeight, topControlHeight);
    m_themeButton->setIconSize(QSize(20, 20));
    m_themeButton->setFocusPolicy(Qt::TabFocus);
    m_themeButton->setAccessibleName(tr("Переключить тему"));
    m_themeButton->setToolTip(tr("Переключить светлую и тёмную тему"));
    m_themeButton->setCursor(Qt::PointingHandCursor);

    topLayout->addWidget(m_search);
    topLayout->addStretch();
    topLayout->addWidget(m_connection);
    topLayout->addWidget(m_themeButton);

    m_stack = new QStackedWidget(content);
    m_stack->setObjectName(QStringLiteral("Content"));
    auto *topBarDivider = new QFrame(content);
    topBarDivider->setObjectName(QStringLiteral("TopBarDivider"));
    topBarDivider->setFixedHeight(1);
    contentLayout->addWidget(topBar);
    contentLayout->addWidget(topBarDivider);
    contentLayout->addWidget(m_stack, 1);

    root->addWidget(sidebar);
    root->addWidget(content, 1);
    setCentralWidget(central);

    statusBar()->setSizeGripEnabled(false);
    statusBar()->showMessage(tr("Готово"));

    connect(settingsButton, &QPushButton::clicked, this, &MainWindow::settingsRequested);
    connect(m_navigation, &QListWidget::currentRowChanged,
            m_stack, &QStackedWidget::setCurrentIndex);
    connect(m_navigation, &QListWidget::currentRowChanged, this, [this](int row) {
        updateThemeButton();
        emit currentPageChanged(row);
        for (int i = 0; i < m_navigation->count(); ++i) {
            QListWidgetItem *item = m_navigation->item(i);
            const bool selected = i == m_navigation->currentRow();
            item->setIcon(Theme::lineIcon(i, Theme::instance().color(
                selected ? Theme::Role::AccentText : Theme::Role::Muted)));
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
                selected ? Theme::Role::AccentText : Theme::Role::Muted)));
        }
    });

    updateThemeButton();
    updateLogo();
}

void MainWindow::addPage(const QString &title, QWidget *page)
{
    auto *item = new QListWidgetItem(title, m_navigation);
    item->setSizeHint(QSize(0, 46));
    const int index = m_navigation->count() - 1;
    item->setIcon(Theme::lineIcon(index, Theme::instance().color(
        index == m_navigation->currentRow() ? Theme::Role::AccentText : Theme::Role::Muted)));
    m_stack->addWidget(page);
    if (m_navigation->count() == 1)
        m_navigation->setCurrentRow(0);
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

void MainWindow::setConnectionState(bool online)
{
    const QString state = online ? QStringLiteral("online") : QStringLiteral("offline");
    if (m_connection->property("state").toString() == state)
        return;

    m_connectionText->setText(online ? tr("Сервер доступен") : tr("Нет связи"));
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
