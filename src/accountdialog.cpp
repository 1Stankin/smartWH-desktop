#include "accountdialog.h"
#include "apiclient.h"
#include "ui_accountdialog.h"

#include <QJsonDocument>
#include <QNetworkReply>

AccountDialog::AccountDialog(ApiClient *api, QWidget *parent)
    : QDialog(parent)
    , m_ui(std::make_unique<Ui::AccountDialog>())
    , m_api(api)
{
    m_ui->setupUi(this);
    showStatus({});
    m_ui->buttons->button(QDialogButtonBox::Close)->setText(tr("Закрыть"));
    connect(m_ui->buttons, &QDialogButtonBox::rejected, this, &AccountDialog::reject);
    connect(m_ui->accountSubmit, &QPushButton::clicked, this, &AccountDialog::submitCredentials);
    connect(m_ui->logoutButton, &QPushButton::clicked, this, [this] {
        send(Action::SignOut, QStringLiteral("/auth/logout"), {});
    });
    connect(m_api, &ApiClient::sessionChanged, this, [this] {
        m_ui->accountPassword->clear();
        updateForm();
    });
    connect(m_api, &ApiClient::serverChanged, this, [this] {
        m_serverChanged = true;
        QDialog::reject();
    });
    updateForm();
    m_ui->accountLogin->setFocus();
}

AccountDialog::~AccountDialog() = default;

void AccountDialog::reject()
{
    if (!m_busy)
        QDialog::reject();
}

void AccountDialog::updateForm()
{
    const bool member = m_api->signedIn();
    setWindowTitle(member ? tr("Аккаунт сотрудника") : tr("Вход в аккаунт"));
    m_ui->guestPanel->setVisible(!member);
    m_ui->memberPanel->setVisible(member);
    const bool allowed = m_api->canSendCredentials();
    m_ui->guestPanel->setEnabled(!m_busy && allowed);
    const bool remoteHttp = m_api->usesRemoteHttp();
    if (remoteHttp && allowed)
        m_ui->httpWarning->setText(tr("HTTP не шифрует пароль и токен сеанса. Входите только в доверенной сети с тестовой учётной записью."));
    m_ui->httpWarning->setVisible(!member && remoteHttp);
    m_ui->serverAddress->setText(tr("Сервер: %1").arg(m_api->serverAddress()));
    m_ui->memberPanel->setEnabled(!m_busy);
    m_ui->buttons->setEnabled(!m_busy);
    const QString role = m_api->isAdmin() ? tr("Администратор") : tr("Сотрудник");
    m_ui->identity->setText(tr("%1 (%2) · %3\nСеанс активен до %4")
        .arg(m_api->accountName(), m_api->accountLogin(), role,
             m_api->sessionExpiry().toLocalTime().toString(QStringLiteral("dd.MM.yyyy HH:mm"))));
    if (!allowed && !remoteHttp)
        showStatus(tr("В настройках укажите HTTP- или HTTPS-адрес сервера без логина, пароля, параметров и фрагмента."));
}

void AccountDialog::submitCredentials()
{
    const QString login = m_ui->accountLogin->text().trimmed();
    const QString password = m_ui->accountPassword->text();
    if (login.isEmpty() || password.isEmpty()) {
        showStatus(tr("Введите логин и пароль."));
        return;
    }
    send(Action::SignIn, QStringLiteral("/auth/login"), {{"login", login}, {"password", password}});
}

void AccountDialog::send(Action action, const QString &path, const QJsonObject &body)
{
    if (m_busy || !m_api->canSendCredentials())
        return;
    m_busy = true;
    updateForm();
    showStatus(tr("Ожидание ответа сервера…"));
    QNetworkReply *reply = m_api->post(path, body);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, action, reply] { finish(action, reply); });
}

void AccountDialog::finish(Action action, QNetworkReply *reply)
{
    if (m_serverChanged)
        return;
    m_busy = false;
    updateForm();
    if (!ApiClient::isSuccess(reply)) {
        const QString error = ApiClient::errorMessage(reply);
        if (action == Action::SignOut) {
            m_api->clearSession();
            showStatus(tr("Вы вышли на этом компьютере. Ответ сервера: %1").arg(error));
        } else {
            showStatus(error);
        }
        return;
    }
    if (action == Action::SignIn) {
        const QJsonObject result = QJsonDocument::fromJson(reply->readAll()).object();
        if (!m_api->setSession(result)) {
            showStatus(tr("Сервер вернул неполные данные аккаунта."));
            return;
        }
    } else {
        m_api->clearSession();
    }
    accept();
}

void AccountDialog::showStatus(const QString &message)
{
    m_ui->accountStatus->setText(message);
    m_ui->accountStatus->setVisible(!message.isEmpty());
}
