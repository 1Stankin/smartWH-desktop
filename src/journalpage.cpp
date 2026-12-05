#include "journalpage.h"
#include "theme.h"
#include "models.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableView>
#include <QVBoxLayout>

JournalPage::JournalPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(Theme::ContentInset, 22, Theme::ContentInset, 24);
    root->setSpacing(16);

    auto *header = new QHBoxLayout;
    auto *heading = new QVBoxLayout;
    auto *title = new QLabel(tr("Журнал операций"));
    title->setObjectName(QStringLiteral("PageTitle"));
    auto *subtitle = new QLabel(tr("Успешные операции склада, полученные с сервера."));
    subtitle->setObjectName(QStringLiteral("PageSubtitle"));
    heading->addWidget(title);
    heading->addWidget(subtitle);
    heading->setSpacing(3);

    m_refresh = new QPushButton(tr("Обновить"));
    m_refresh->setProperty("variant", QStringLiteral("secondary"));

    header->addLayout(heading);
    header->addStretch();
    header->addWidget(m_refresh);
    root->addLayout(header);

    auto *card = new QFrame;
    card->setObjectName(QStringLiteral("Card"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 18, 18, 18);
    cardLayout->setSpacing(12);

    auto *cardHeader = new QHBoxLayout;
    auto *cardTitle = new QLabel(tr("Последние операции"));
    cardTitle->setObjectName(QStringLiteral("SectionTitle"));
    m_summary = new QLabel(tr("Записей: 0"));
    m_summary->setObjectName(QStringLiteral("Muted"));
    cardHeader->addWidget(cardTitle);
    cardHeader->addStretch();
    cardHeader->addWidget(m_summary);

    m_entries = new QTableView;
    m_entries->setObjectName(QStringLiteral("JournalTable"));
    m_entries->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_entries->setSelectionMode(QAbstractItemView::SingleSelection);
    m_entries->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_entries->setAlternatingRowColors(true);
    m_entries->setSortingEnabled(false);
    m_entries->verticalHeader()->hide();
    m_entries->horizontalHeader()->setHighlightSections(false);
    m_entries->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

    auto *hint = new QLabel(tr("Журнал обновляется автоматически. В него попадают только выполненные операции."));
    hint->setObjectName(QStringLiteral("Muted"));
    hint->setWordWrap(true);

    cardLayout->addLayout(cardHeader);
    cardLayout->addWidget(m_entries, 1);
    cardLayout->addWidget(hint);
    root->addWidget(card, 1);

    connect(m_refresh, &QPushButton::clicked, this, &JournalPage::refreshRequested);
}

void JournalPage::setEntriesModel(LogTableModel *model)
{
    m_entries->setModel(model);
    if (model && model->columnCount() > 2)
        m_entries->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
}

void JournalPage::setSummary(int count)
{
    m_summary->setText(tr("Записей: %1").arg(count));
}
