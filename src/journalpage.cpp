#include "journalpage.h"
#include "models.h"
#include "ui_journalpage.h"

#include <QHeaderView>
#include <QLabel>
#include <QTableView>

JournalPage::JournalPage(QWidget *parent)
    : QWidget(parent)
{
    Ui::JournalPage ui;
    ui.setupUi(this);
    m_entries = ui.JournalTable;
    m_summary = ui.entryCount;
    m_entries->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
}

void JournalPage::setEntriesModel(LogTableModel *model)
{
    setSortableTableModel(m_entries, model, 0, Qt::DescendingOrder);
    if (model && model->columnCount() > 2)
        m_entries->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
}

void JournalPage::setSummary(int count)
{
    m_summary->setText(tr("Записей: %1").arg(count));
}
