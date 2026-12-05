#include "mainwindow.h"
#include "theme.h"
#include "ui_mainwindow.h"

#include <QApplication>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    Ui::MainWindow ui;
    ui.setupUi(this);
    m_navigation = ui.Navigation;
    m_stack = ui.Content;
    m_connection = ui.ConnectionPill;
    m_connectionText = ui.ConnectionText;
    m_search = ui.GlobalSearch;
    m_themeButton = ui.ThemeButton;
    m_settingsButton = ui.settingsButton;
    m_logo = ui.BrandLogo;

    statusBar()->showMessage(tr("Готово"));
    connect(m_settingsButton, &QPushButton::clicked, this, &MainWindow::settingsRequested);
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
