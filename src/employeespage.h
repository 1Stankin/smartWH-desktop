#pragma once

#include <QDateTime>
#include <QWidget>

class ApiClient;
class QBoxLayout;
class QFrame;
class QLabel;
class QNetworkReply;
class QPushButton;
class QResizeEvent;
class QShowEvent;
class QTableWidget;
class QTimer;

class EmployeesPage : public QWidget
{
    Q_OBJECT

public:
    explicit EmployeesPage(ApiClient *api, QWidget *parent = nullptr);

public slots:
    void refresh();

signals:
    void accountRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void resetAccount();
    void issueCode();
    void clearCode();
    void updateTheme();
    void updateAvatars();
    void setRosterStatus(const QString &message, bool retry = false);

    ApiClient *m_api;
    QBoxLayout *m_heading;
    QBoxLayout *m_cards;
    QFrame *m_roster;
    QFrame *m_access;
    QFrame *m_codePanel;
    QTableWidget *m_table;
    QLabel *m_accessMessage;
    QLabel *m_rosterStatus;
    QLabel *m_codeStatus;
    QLabel *m_codeLabel;
    QLabel *m_qr;
    QLabel *m_expiry;
    QLabel *m_oneUse;
    QPushButton *m_account;
    QPushButton *m_add;
    QPushButton *m_retry;
    QPushButton *m_copy;
    QTimer *m_expiryTimer;
    QNetworkReply *m_rosterReply = nullptr;
    QNetworkReply *m_issueReply = nullptr;
    QString m_rawCode;
    QDateTime m_validUntil;
};
