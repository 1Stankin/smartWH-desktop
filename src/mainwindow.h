#pragma once

#include <QMainWindow>

class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QListWidget;
class QStackedWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

    void addPage(const QString &title, QWidget *page);
    void setCurrentPage(int index);
    void setServerAddress(const QString &address);
    void setConnectionState(bool online);
    void showStatusMessage(const QString &message, int timeout = 5000);

signals:
    void settingsRequested();
    void globalSearchRequested(const QString &query);
    void currentPageChanged(int index);

private:
    void updateThemeButton();
    void updateLogo();

    QListWidget *m_navigation = nullptr;
    QStackedWidget *m_stack = nullptr;
    QFrame *m_connection = nullptr;
    QLabel *m_connectionText = nullptr;
    QLineEdit *m_search = nullptr;
    QPushButton *m_themeButton = nullptr;
    QPushButton *m_settingsButton = nullptr;
    QLabel *m_logo = nullptr;
};
