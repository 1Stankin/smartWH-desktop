#include "employeespage.h"

#include "apiclient.h"
#include "theme.h"

#include <QApplication>
#include <QBoxLayout>
#include <QBuffer>
#include <QClipboard>
#include <QFrame>
#include <QHeaderView>
#include <QImageReader>
#include <QJsonDocument>
#include <QLabel>
#include <QLocale>
#include <QNetworkReply>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTableWidget>
#include <QTimer>

#include <limits>

namespace {

constexpr int InvitationQrSide = 196;

QPixmap invitationMatrix(const QString &encoded)
{
    // Even a small PNG can advertise a very large uncompressed image.
    if (encoded.isEmpty() || encoded.size() > 64 * 1024)
        return {};
    QBuffer buffer;
    buffer.setData(QByteArray::fromBase64(encoded.toLatin1(), QByteArray::AbortOnBase64DecodingErrors));
    if (buffer.data().isEmpty())
        return {};
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "png");
    reader.setAutoDetectImageFormat(false);
    const QSize size = reader.size();
    if (size.isEmpty() || size.width() != size.height() || size.width() > 1024)
        return {};
    const QImage image = reader.read();
    if (image.isNull())
        return {};

    // The top edge of the first QR finder is exactly seven dark modules.
    const int side = image.width();
    int corner = 0;
    while (corner < side && qGray(image.pixel(corner, corner)) > 127)
        ++corner;
    int finder = 0;
    while (corner + finder < side && qGray(image.pixel(corner + finder, corner)) <= 127)
        ++finder;
    if (finder == 0 || finder % 7 != 0)
        return {};
    const int pitch = finder / 7;
    const int modules = side / pitch;
    if (side % pitch != 0 || modules > InvitationQrSide)
        return {};
    return QPixmap::fromImage(image.scaled(modules, modules, Qt::IgnoreAspectRatio, Qt::FastTransformation));
}

class InvitationQrLabel final : public QLabel
{
public:
    InvitationQrLabel()
    {
        setObjectName(QStringLiteral("invitationQr"));
        setAccessibleName(tr("QR-код для регистрации сотрудника"));
        setFixedSize(InvitationQrSide, InvitationQrSide);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const QPixmap matrix = pixmap();
#else
        const QPixmap matrix = pixmap(Qt::ReturnByValue);
#endif
        if (matrix.isNull())
            return;
        // Recompute physical module size when the window moves between screens.
        const qreal dpr = devicePixelRatioF();
        const int area = qRound(width() * dpr);
        const int side = area / matrix.width() * matrix.width();
        const int offset = (area - side) / 2;
        QPainter painter(this);
        painter.scale(1 / dpr, 1 / dpr);
        painter.fillRect(QRect(0, 0, area, area), Qt::white);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        painter.drawPixmap(QRect(offset, offset, side, side), matrix);
    }
};

class EmployeeTable : public QTableWidget
{
public:
    EmployeeTable() : QTableWidget(0, 2) {}

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QTableWidget::resizeEvent(event);
        horizontalHeader()->resizeSection(0, viewport()->width() * 3 / 5);
    }
};

QLabel *label(const QString &text, const char *role = "Muted")
{
    auto *widget = new QLabel(text);
    widget->setProperty("styleRole", role);
    widget->setTextFormat(Qt::PlainText);
    widget->setWordWrap(true);
    return widget;
}

QFrame *card()
{
    auto *frame = new QFrame;
    frame->setProperty("styleRole", "Card");
    frame->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    return frame;
}

QVBoxLayout *cardLayout(QFrame *frame)
{
    auto *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(21, 19, 21, 19);
    layout->setSpacing(12);
    return layout;
}

QIcon avatar(const QString &name, const QString &login, qreal scale)
{
    const QStringList words = name.simplified().split(QLatin1Char(' '));
    QString initials = words.first().left(1);
    if (words.size() > 1)
        initials += words.last().left(1);

    constexpr int size = 36;
    QPixmap pixmap(qRound(size * scale), qRound(size * scale));
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto &theme = Theme::instance();
    const auto hue = int(qHash(login, 0) % 360);
    painter.setBrush(QColor::fromHsl(hue, theme.isDark() ? 46 : 84, theme.isDark() ? 54 : 231));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QRectF(0, 0, size, size));
    QFont font = QApplication::font();
    font.setPixelSize(13);
    font.setWeight(QFont::Bold);
    painter.setFont(font);
    painter.setPen(theme.color(Theme::Role::Text));
    painter.drawText(QRect(0, 0, size, size), Qt::AlignCenter, initials.toUpper());
    return QIcon(pixmap);
}

} // namespace

EmployeesPage::EmployeesPage(ApiClient *api, QWidget *parent)
    : QWidget(parent), m_api(api)
{
    setObjectName(QStringLiteral("EmployeesPage"));
    setMinimumWidth(1);
    setAttribute(Qt::WA_StyledBackground);
    auto *page = new QVBoxLayout(this);
    page->setContentsMargins(34, 30, 34, 24);
    page->setSpacing(28);
    m_heading = new QHBoxLayout;
    auto *titles = new QVBoxLayout;
    titles->setSpacing(4);
    titles->addWidget(label(tr("Сотрудники"), "PageTitle"));
    titles->addWidget(label(tr("Доступ сотрудников к мобильному приложению склада"), "PageSubtitle"));
    m_heading->addLayout(titles, 1);
    m_add = new QPushButton(tr("Добавить сотрудника"));
    m_add->setMinimumHeight(44);
    m_add->setAccessibleName(tr("Добавить сотрудника"));
    m_add->setObjectName(QStringLiteral("addEmployeeButton"));
    m_heading->addWidget(m_add, 0, Qt::AlignLeft | Qt::AlignTop);
    page->addLayout(m_heading);

    m_access = card();
    auto *accessLayout = cardLayout(m_access);
    m_accessMessage = label({});
    accessLayout->addWidget(m_accessMessage);
    page->addWidget(m_access);

    m_cards = new QHBoxLayout;
    m_cards->setSpacing(18);
    m_roster = card();
    auto *roster = cardLayout(m_roster);
    roster->addWidget(label(tr("Учётные записи"), "SectionTitle"));
    roster->addWidget(label(tr("Зарегистрированы в приложении")));
    m_table = new EmployeeTable;
    m_table->setObjectName(QStringLiteral("EmployeesTable"));
    m_table->setAccessibleName(tr("Учётные записи сотрудников"));
    m_table->setHorizontalHeaderLabels({tr("Сотрудник"), tr("Логин")});
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setMinimumSectionSize(40);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(58);
    m_table->setShowGrid(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setIconSize(QSize(36, 36));
    m_table->setMinimumWidth(1);
    roster->addWidget(m_table);
    m_rosterStatus = label({});
    m_rosterStatus->setObjectName(QStringLiteral("rosterStatus"));
    roster->addWidget(m_rosterStatus);
    m_retry = new QPushButton(tr("Повторить загрузку"));
    m_retry->setObjectName(QStringLiteral("retryEmployeesButton"));
    roster->addWidget(m_retry, 0, Qt::AlignLeft);
    m_cards->addWidget(m_roster, 2, Qt::AlignTop);

    m_codePanel = card();
    m_codePanel->setObjectName(QStringLiteral("codePanel"));
    auto *panel = cardLayout(m_codePanel);
    auto *panelHeading = new QHBoxLayout;
    panelHeading->addWidget(label(tr("Код регистрации"), "SectionTitle"), 1);
    auto *close = new QPushButton(QStringLiteral("×"));
    close->setObjectName(QStringLiteral("closeCodeButton"));
    close->setAccessibleName(tr("Закрыть панель кода"));
    close->setToolTip(close->accessibleName());
    close->setProperty("variant", "link");
    close->setFixedSize(28, 28);
    panelHeading->addWidget(close);
    panel->addLayout(panelHeading);
    m_codeStatus = label({});
    m_codeStatus->setObjectName(QStringLiteral("codeStatus"));
    panel->addWidget(m_codeStatus);
    m_qr = new InvitationQrLabel;
    panel->addWidget(m_qr, 0, Qt::AlignHCenter);
    m_codeLabel = label({});
    m_codeLabel->setObjectName(QStringLiteral("invitationCode"));
    m_codeLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_codeLabel->setWordWrap(false);
    m_codeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_codeLabel->setMinimumHeight(56);
    panel->addWidget(m_codeLabel);
    m_expiry = label({});
    m_expiry->setObjectName(QStringLiteral("expiryLabel"));
    panel->addWidget(m_expiry);
    m_copy = new QPushButton(tr("Скопировать код"));
    m_copy->setMinimumHeight(44);
    m_copy->setObjectName(QStringLiteral("copyCodeButton"));
    panel->addWidget(m_copy);
    m_oneUse = label(tr("Код можно использовать один раз."));
    panel->addWidget(m_oneUse);
    m_cards->addWidget(m_codePanel, 1, Qt::AlignTop);
    page->addLayout(m_cards);

    m_account = new QPushButton;
    m_account->setObjectName(QStringLiteral("accountButton"));
    m_account->setProperty("variant", "link");
    page->addWidget(m_account, 0, Qt::AlignLeft);
    page->addStretch();
    m_expiryTimer = new QTimer(this);
    m_expiryTimer->setSingleShot(true);
    m_expiryTimer->setTimerType(Qt::PreciseTimer);
    connect(m_expiryTimer, &QTimer::timeout, this, [this] {
        clearCode();
        m_codeStatus->setText(tr("Срок действия кода истёк. Нажмите «Добавить сотрудника», чтобы получить новый."));
    });
    connect(m_account, &QPushButton::clicked, this, &EmployeesPage::accountRequested);
    connect(m_add, &QPushButton::clicked, this, &EmployeesPage::issueCode);
    connect(m_retry, &QPushButton::clicked, this, &EmployeesPage::refresh);
    connect(close, &QPushButton::clicked, this, [this] {
        clearCode();
        m_codePanel->hide();
    });
    connect(m_copy, &QPushButton::clicked, this, [this] {
        if (m_api->isAdmin() && !m_rawCode.isEmpty() && m_validUntil > QDateTime::currentDateTimeUtc()) {
            QApplication::clipboard()->setText(m_rawCode);
            m_copy->setText(tr("Скопировано"));
        }
    });
    connect(m_api, &ApiClient::sessionChanged, this, &EmployeesPage::resetAccount);
    connect(m_api, &ApiClient::serverChanged, this, &EmployeesPage::resetAccount);
    connect(&Theme::instance(), &Theme::changed, this, &EmployeesPage::updateTheme);
    updateTheme();
    resetAccount();
}

void EmployeesPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    const int margin = width() < 780 ? 18 : 34;
    layout()->setContentsMargins(margin, 30, margin, 24);
    m_heading->setDirection(width() < 575 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    // Keep a newly issued code in view above the roster in a single column.
    m_cards->setDirection(width() < 780 ? QBoxLayout::BottomToTop : QBoxLayout::LeftToRight);
}

void EmployeesPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
}

void EmployeesPage::resetAccount()
{
    // Clear the reply pointers first: abort() may emit finished() synchronously.
    auto *roster = m_rosterReply;
    auto *issue = m_issueReply;
    m_rosterReply = nullptr;
    m_issueReply = nullptr;
    if (roster)
        roster->abort();
    if (issue)
        issue->abort();
    clearCode();
    m_codeStatus->clear();
    m_codePanel->hide();
    m_table->setRowCount(0);
    setRosterStatus({});
    const bool admin = m_api->isAdmin();
    m_access->setVisible(!admin);
    m_roster->setVisible(admin);
    m_add->setVisible(admin);
    m_add->setEnabled(admin);
    m_account->setText(m_api->signedIn() ? tr("Мой аккаунт") : tr("Войти"));
    m_accessMessage->setText(m_api->signedIn()
        ? tr("Список сотрудников и выдача кодов доступны администратору.")
        : tr("Войдите под учётной записью администратора, чтобы добавлять сотрудников."));
    if (admin && isVisible())
        refresh();
}

void EmployeesPage::setRosterStatus(const QString &message, bool retry)
{
    m_rosterStatus->setText(message);
    m_rosterStatus->setVisible(!message.isEmpty());
    m_table->setVisible(message.isEmpty() && m_table->rowCount() > 0);
    m_retry->setVisible(retry);
}

void EmployeesPage::refresh()
{
    if (!m_api->isAdmin() || m_rosterReply)
        return;

    setRosterStatus(tr("Загрузка сотрудников…"));
    QNetworkReply *reply = m_api->get(QStringLiteral("/employees"));
    m_rosterReply = reply;
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (m_rosterReply != reply)
            return;
        m_rosterReply = nullptr;
        m_table->setRowCount(0);
        if (!ApiClient::isSuccess(reply)) {
            setRosterStatus(ApiClient::errorMessage(reply), true);
            return;
        }

        const auto employees = QJsonDocument::fromJson(reply->readAll()).object().value("employees");
        if (!employees.isArray()) {
            setRosterStatus(tr("Сервер вернул некорректный список сотрудников."), true);
            return;
        }
        const auto entries = employees.toArray();
        m_table->setRowCount(entries.size());
        for (int row = 0; row < entries.size(); ++row) {
            const QJsonObject employee = entries.at(row).toObject();
            const QString name = employee.value("name").toString();
            const QString login = employee.value("login").toString();
            if (name.trimmed().isEmpty() || login.trimmed().isEmpty()) {
                m_table->setRowCount(0);
                setRosterStatus(tr("Сервер вернул неполную запись сотрудника."), true);
                return;
            }
            auto *nameItem = new QTableWidgetItem(name);
            auto *loginItem = new QTableWidgetItem(login);
            auto nameFont = m_table->font();
            nameFont.setPixelSize(14);
            nameFont.setWeight(QFont::DemiBold);
            nameItem->setFont(nameFont);
            nameItem->setToolTip(name.toHtmlEscaped());
            loginItem->setToolTip(login.toHtmlEscaped());
            QFont loginFont = Theme::monoFont();
            loginFont.setPixelSize(14);
            loginItem->setFont(loginFont);
            m_table->setItem(row, 0, nameItem);
            m_table->setItem(row, 1, loginItem);
        }
        updateAvatars();
        m_table->setFixedHeight(m_table->horizontalHeader()->height() + 2
            + qMin(m_table->rowCount(), 8) * m_table->verticalHeader()->defaultSectionSize());
        setRosterStatus(entries.isEmpty() ? tr("Зарегистрированных сотрудников пока нет.") : QString());
    });
}

void EmployeesPage::clearCode()
{
    m_rawCode.clear();
    m_validUntil = {};
    m_expiryTimer->stop();
    m_qr->clear();
    m_qr->hide();
    m_codeLabel->clear();
    m_codeLabel->hide();
    m_expiry->clear();
    m_expiry->hide();
    m_copy->hide();
    m_oneUse->hide();
}

void EmployeesPage::issueCode()
{
    if (!m_api->isAdmin() || m_issueReply)
        return;
    clearCode();
    m_codeStatus->setText(tr("Получение кода…"));
    m_codePanel->show();
    m_add->setEnabled(false);

    QNetworkReply *reply = m_api->post(QStringLiteral("/employees/invitations"), QJsonObject{});
    m_issueReply = reply;
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (m_issueReply != reply)
            return;
        m_issueReply = nullptr;
        m_add->setEnabled(m_api->isAdmin());
        if (m_codePanel->isHidden())
            return;
        if (!ApiClient::isSuccess(reply)) {
            m_codeStatus->setText(ApiClient::errorMessage(reply));
            return;
        }

        const QJsonObject result = QJsonDocument::fromJson(reply->readAll()).object();
        const QString code = result.value("code").toString();
        const QDateTime expiry = QDateTime::fromString(result.value("expires_at").toString(), Qt::ISODate);
        const qint64 remaining = QDateTime::currentDateTimeUtc().msecsTo(expiry);
        if (code.isEmpty() || !expiry.isValid() || remaining <= 0) {
            m_codeStatus->setText(tr("Сервер вернул некорректный код или срок действия."));
            return;
        }

        m_rawCode = code;
        m_validUntil = expiry;
        QStringList groups;
        for (int i = 0; i < code.size(); i += 4)
            groups.append(code.mid(i, 4));
        m_codeLabel->setText(groups.join(QLatin1Char(' ')));
        const QPixmap matrix = invitationMatrix(result.value("qr_png_base64").toString());
        if (!matrix.isNull()) {
            m_qr->setPixmap(matrix);
            m_qr->show();
            m_codeStatus->setText(tr("Сотрудник может отсканировать QR-код или ввести код вручную."));
        } else {
            m_codeStatus->setText(tr("Передайте этот код сотруднику для регистрации в мобильном приложении."));
        }
        m_expiry->setText(tr("Действует до %1").arg(QLocale(QLocale::Russian).toString(
            expiry.toLocalTime(), QStringLiteral("d MMMM, HH:mm"))));
        m_copy->setText(tr("Скопировать код"));
        m_codeLabel->show();
        m_expiry->show();
        m_copy->show();
        m_oneUse->show();
        m_expiryTimer->start(int(qMin<qint64>(remaining, std::numeric_limits<int>::max())));
    });
}

void EmployeesPage::updateTheme()
{
    const auto &theme = Theme::instance();
    const auto color = [&theme](Theme::Role role) { return theme.color(role).name(); };
    setStyleSheet(QStringLiteral(
        "QWidget#EmployeesPage { background: %1; }"
        "QLabel[styleRole='PageTitle'] { font-size: 32px; font-weight: 650; }"
        "QLabel[styleRole='PageSubtitle'] { font-size: 15px; }"
        "QLabel[styleRole='SectionTitle'] { font-size: 20px; font-weight: 600; }"
        "QLabel[styleRole='Muted'] { font-size: 14px; }"
        "QTableWidget#EmployeesTable::item { border-bottom: 1px solid %2; }"
        "QTableWidget#EmployeesTable QHeaderView::section { font-size: 12px; }")
        .arg(theme.isDark() ? color(Theme::Role::Background) : QStringLiteral("#FBFAF9"),
             color(Theme::Role::Border)));
    m_add->setStyleSheet(QStringLiteral(
        "QPushButton:enabled { background: %1; color: %2; border-color: %1; }"
        "QPushButton:enabled:hover, QPushButton:enabled:focus { background: %3; }")
        .arg(color(Theme::Role::Accent), color(Theme::Role::AccentText), color(Theme::Role::AccentHover)));
    QPixmap plus(qRound(16 * devicePixelRatioF()), qRound(16 * devicePixelRatioF()));
    plus.setDevicePixelRatio(devicePixelRatioF());
    plus.fill(Qt::transparent);
    {
        QPainter painter(&plus);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(theme.color(Theme::Role::AccentText), 1.6, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(8, 3.5), QPointF(8, 12.5));
        painter.drawLine(QPointF(3.5, 8), QPointF(12.5, 8));
    }
    m_add->setIcon(QIcon(plus));
    m_copy->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; color: %2; border-color: %1; }"
        "QPushButton:hover, QPushButton:focus { border-color: %3; }")
        .arg(color(Theme::Role::Text), color(Theme::Role::Card), color(Theme::Role::Accent)));
    QPixmap copy(plus.size());
    copy.setDevicePixelRatio(plus.devicePixelRatio());
    copy.fill(Qt::transparent);
    {
        QPainter painter(&copy);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(theme.color(Theme::Role::Card), 1.25));
        painter.drawRoundedRect(QRectF(2, 4, 9.5, 10.5), 1.5, 1.5);
        painter.drawLine(QPointF(5.5, 1.5), QPointF(13.5, 1.5));
        painter.drawLine(QPointF(13.5, 1.5), QPointF(13.5, 11));
    }
    m_copy->setIcon(QIcon(copy));
    m_codeLabel->setStyleSheet(QStringLiteral(
        "QLabel { font-family: 'IBM Plex Mono'; font-size: 24px; font-weight: 600; padding-left: 18px; "
        "background: %1; color: %2; border: 1px solid %3; border-radius: 10px; }")
        .arg(color(Theme::Role::CardAlt), color(Theme::Role::Text), color(Theme::Role::Border)));
    updateAvatars();
}

void EmployeesPage::updateAvatars()
{
    for (int row = 0; row < m_table->rowCount(); ++row) {
        auto *name = m_table->item(row, 0);
        auto *login = m_table->item(row, 1);
        name->setIcon(avatar(name->text(), login->text(), devicePixelRatioF()));
        login->setForeground(Theme::instance().color(Theme::Role::Muted));
    }
}
