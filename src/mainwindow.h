#pragma once

#include "connectionstatus.h"

#include <QMainWindow>

class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QResizeEvent;
class QListWidget;
class QStackedWidget;
class QVBoxLayout;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

    void addPage(const QString &title, QWidget *page);
    void setCurrentPage(int index);
    void setServerAddress(const QString &address);
    void setConnectionState(ConnectionStatus status);
    void showStatusMessage(const QString &message, int timeout = 5000);

signals:
    void refreshRequested(QWidget *page);
    void settingsRequested();
    void globalSearchRequested(const QString &query);
    void currentPageChanged(int index);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateThemeButton();
    void updateLogo();
    void setSidebarCompact(bool compact);

    QListWidget *m_navigation = nullptr;
    QStackedWidget *m_stack = nullptr;
    QFrame *m_connection = nullptr;
    QLabel *m_connectionText = nullptr;
    QLineEdit *m_search = nullptr;
    QPushButton *m_themeButton = nullptr;
    QPushButton *m_settingsButton = nullptr;
    QPushButton *m_sidebarToggle = nullptr;
    QFrame *m_sidebar = nullptr;
    QVBoxLayout *m_sidebarLayout = nullptr;
    QLabel *m_logo = nullptr;
    QLabel *m_brandTitle = nullptr;
    bool m_sidebarCompact = false;
    bool m_sidebarManuallySet = false;
};
