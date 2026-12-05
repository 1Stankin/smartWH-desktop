#include "homepage.h"
#include "domain.h"
#include "theme.h"

#include <QDate>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace {

QFrame *makeMetricCard(const QString &caption, QLabel **valueLabel, QLabel **iconLabel)
{
    auto *card = new QFrame;
    card->setObjectName(QStringLiteral("MetricCard"));
    auto *layout = new QHBoxLayout(card);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(12);

    auto *icon = new QLabel(card);
    icon->setObjectName(QStringLiteral("MetricIcon"));
    icon->setAlignment(Qt::AlignCenter);
    icon->setFixedSize(42, 42);

    auto *textLayout = new QVBoxLayout;
    textLayout->setSpacing(2);
    auto *captionLabel = new QLabel(caption, card);
    captionLabel->setObjectName(QStringLiteral("MetricCaption"));
    auto *value = new QLabel(QStringLiteral("—"), card);
    value->setObjectName(QStringLiteral("MetricValue"));
    textLayout->addWidget(captionLabel);
    textLayout->addWidget(value);

    layout->addWidget(icon);
    layout->addLayout(textLayout, 1);

    *valueLabel = value;
    *iconLabel = icon;
    return card;
}

}

HomePage::HomePage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 22, 28, 24);
    root->setSpacing(16);

    auto *header = new QVBoxLayout;
    header->setSpacing(3);
    auto *title = new QLabel(tr("Добрый день"), this);
    title->setObjectName(QStringLiteral("PageTitle"));
    const QString date = QLocale(QLocale::Russian)
                             .toString(QDate::currentDate(), QStringLiteral("d MMMM, dddd"));
    auto *subtitle = new QLabel(tr("Склад №1 · %1").arg(date), this);
    subtitle->setObjectName(QStringLiteral("PageSubtitle"));
    header->addWidget(title);
    header->addWidget(subtitle);
    root->addLayout(header);

    auto *status = new QFrame(this);
    status->setObjectName(QStringLiteral("StatusBanner"));
    status->setProperty("state", QStringLiteral("pending"));
    auto *statusLayout = new QHBoxLayout(status);
    statusLayout->setContentsMargins(16, 12, 16, 12);
    statusLayout->setSpacing(12);
    m_statusDot = new QLabel(QStringLiteral("●"), status);
    m_statusDot->setObjectName(QStringLiteral("StatusDot"));
    m_statusDot->setProperty("state", QStringLiteral("pending"));
    auto *statusText = new QVBoxLayout;
    statusText->setSpacing(1);
    m_statusTitle = new QLabel(tr("Подключение к серверу"), status);
    m_statusTitle->setObjectName(QStringLiteral("StatusTitle"));
    m_statusSubtitle = new QLabel(tr("Проверяем состояние склада"), status);
    m_statusSubtitle->setObjectName(QStringLiteral("StatusSubtitle"));
    statusText->addWidget(m_statusTitle);
    statusText->addWidget(m_statusSubtitle);
    statusLayout->addWidget(m_statusDot);
    statusLayout->addLayout(statusText, 1);
    root->addWidget(status);

    auto *metrics = new QHBoxLayout;
    metrics->setSpacing(14);
    QLabel *icon = nullptr;
    QLabel *value = nullptr;
    QFrame *card = makeMetricCard(tr("Товаров в каталоге"), &value, &icon);
    m_productsValue = value;
    m_metricIcons.append(icon);
    metrics->addWidget(card, 1);

    card = makeMetricCard(tr("Занято ячеек"), &value, &icon);
    m_cellsValue = value;
    m_metricIcons.append(icon);
    metrics->addWidget(card, 1);

    card = makeMetricCard(tr("Новых заданий"), &value, &icon);
    m_tasksValue = value;
    m_metricIcons.append(icon);
    metrics->addWidget(card, 1);

    card = makeMetricCard(tr("Операций в журнале"), &value, &icon);
    m_operationsValue = value;
    m_metricIcons.append(icon);
    metrics->addWidget(card, 1);
    root->addLayout(metrics);

    auto *content = new QHBoxLayout;
    content->setSpacing(16);

    auto *recentCard = new QFrame(this);
    recentCard->setObjectName(QStringLiteral("Card"));
    auto *recentLayout = new QVBoxLayout(recentCard);
    recentLayout->setContentsMargins(18, 18, 18, 18);
    recentLayout->setSpacing(12);

    auto *recentHeader = new QHBoxLayout;
    auto *recentTitle = new QLabel(tr("Последние операции"), recentCard);
    recentTitle->setObjectName(QStringLiteral("SectionTitle"));
    auto *allOperations = new QPushButton(tr("Весь журнал"), recentCard);
    allOperations->setProperty("variant", QStringLiteral("link"));
    allOperations->setCursor(Qt::PointingHandCursor);
    recentHeader->addWidget(recentTitle);
    recentHeader->addStretch();
    recentHeader->addWidget(allOperations);

    m_recent = new QTableWidget(0, 3, recentCard);
    m_recent->setObjectName(QStringLiteral("RecentTable"));
    m_recent->setHorizontalHeaderLabels({tr("Время"), tr("Операция"), tr("Товар")});
    m_recent->verticalHeader()->hide();
    m_recent->horizontalHeader()->setHighlightSections(false);
    m_recent->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_recent->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_recent->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_recent->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_recent->setSelectionMode(QAbstractItemView::NoSelection);
    m_recent->setFocusPolicy(Qt::NoFocus);
    m_recent->setAlternatingRowColors(true);
    m_recent->setShowGrid(false);
    m_recent->verticalHeader()->setDefaultSectionSize(34);

    m_recentEmpty = new QLabel(tr("Операций пока нет. Подтверждённые задания появятся здесь."),
                               recentCard);
    m_recentEmpty->setObjectName(QStringLiteral("Muted"));
    m_recentEmpty->setWordWrap(true);
    m_recentEmpty->setAlignment(Qt::AlignCenter);

    recentLayout->addLayout(recentHeader);
    recentLayout->addWidget(m_recent, 1);
    recentLayout->addWidget(m_recentEmpty, 1);

    auto *actionsCard = new QFrame(this);
    actionsCard->setObjectName(QStringLiteral("Card"));
    actionsCard->setFixedWidth(300);
    auto *actionsLayout = new QVBoxLayout(actionsCard);
    actionsLayout->setContentsMargins(18, 18, 18, 18);
    actionsLayout->setSpacing(10);
    auto *actionsTitle = new QLabel(tr("Быстрый переход"), actionsCard);
    actionsTitle->setObjectName(QStringLiteral("SectionTitle"));
    actionsLayout->addWidget(actionsTitle);

    auto addAction = [&](const QString &text, auto signal) {
        auto *button = new QPushButton(text + QStringLiteral("    →"), actionsCard);
        button->setProperty("variant", QStringLiteral("quick"));
        button->setCursor(Qt::PointingHandCursor);
        actionsLayout->addWidget(button);
        connect(button, &QPushButton::clicked, this, signal);
    };
    addAction(tr("Товары и остатки"), &HomePage::productsRequested);
    addAction(tr("Карта склада"), &HomePage::mapRequested);
    addAction(tr("Задания"), &HomePage::tasksRequested);
    addAction(tr("Журнал операций"), &HomePage::journalRequested);
    actionsLayout->addStretch();

    content->addWidget(recentCard, 1);
    content->addWidget(actionsCard);
    root->addLayout(content, 1);

    connect(allOperations, &QPushButton::clicked, this, &HomePage::journalRequested);
    connect(&Theme::instance(), &Theme::changed, this, &HomePage::updateIcons);

    updateIcons();
    setMetrics(0, 0, 0, 0, 0);
    setRecentOperations({});
}

void HomePage::setMetrics(int products, int cells, int occupied, int newTasks, int operations)
{
    m_productsValue->setText(QString::number(products));
    m_cellsValue->setText(QStringLiteral("%1 / %2").arg(occupied).arg(cells));
    m_tasksValue->setText(QString::number(newTasks));
    m_operationsValue->setText(QString::number(operations));
}

void HomePage::setRecentOperations(const QList<LogEntry> &entries)
{
    m_recent->setRowCount(0);
    const int count = qMin(5, entries.size());
    for (int i = 0; i < count; ++i) {
        const LogEntry &entry = entries.at(i);
        m_recent->insertRow(i);
        auto *timeItem = new QTableWidgetItem(
            entry.timestamp.toLocalTime().toString(QStringLiteral("HH:mm")));
        timeItem->setFont(Theme::monoFont());
        auto *typeItem = new QTableWidgetItem(taskTypeLabel(entry.type));
        auto *productItem = new QTableWidgetItem(entry.productName);
        m_recent->setItem(i, 0, timeItem);
        m_recent->setItem(i, 1, typeItem);
        m_recent->setItem(i, 2, productItem);
    }
    m_recent->setVisible(count > 0);
    m_recentEmpty->setVisible(count == 0);
}

void HomePage::setConnectionState(bool online)
{
    m_statusDot->setProperty("state", online ? QStringLiteral("online")
                                             : QStringLiteral("offline"));
    m_statusDot->style()->unpolish(m_statusDot);
    m_statusDot->style()->polish(m_statusDot);
    auto *banner = m_statusTitle->parentWidget();
    while (banner && banner->objectName() != QStringLiteral("StatusBanner"))
        banner = banner->parentWidget();
    if (banner) {
        banner->setProperty("state", online ? QStringLiteral("online")
                                            : QStringLiteral("offline"));
        banner->style()->unpolish(banner);
        banner->style()->polish(banner);
    }

    m_statusTitle->setText(online ? tr("Склад работает в штатном режиме")
                                  : tr("Нет связи с сервером"));
    m_statusSubtitle->setText(online ? tr("Данные обновляются автоматически")
                                     : tr("Проверьте адрес сервера в настройках"));
}

void HomePage::updateIcons()
{
    const QColor ink = Theme::instance().color(Theme::Role::Accent);
    for (int i = 0; i < m_metricIcons.size(); ++i) {
        m_metricIcons.at(i)->setPixmap(Theme::lineIcon(i + 1, ink).pixmap(22, 22));
    }
}
