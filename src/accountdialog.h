#pragma once

#include <QDialog>
#include <memory>

class ApiClient;
class QJsonObject;
class QNetworkReply;
namespace Ui { class AccountDialog; }

class AccountDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AccountDialog(ApiClient *api, QWidget *parent = nullptr);
    ~AccountDialog() override;

protected:
    void reject() override;

private:
    enum class Action { SignIn, SignOut };

    void updateForm();
    void submitCredentials();
    void send(Action action, const QString &path, const QJsonObject &body);
    void finish(Action action, QNetworkReply *reply);
    void showStatus(const QString &message);

    std::unique_ptr<Ui::AccountDialog> m_ui;
    ApiClient *m_api;
    bool m_busy = false;
    bool m_serverChanged = false;
};
