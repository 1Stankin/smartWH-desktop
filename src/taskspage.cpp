#include "taskspage.h"
#include "theme.h"
#include "domain.h"
#include "models.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QPushButton>
#include <QTableView>
#include <QVBoxLayout>

TasksPage::TasksPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(Theme::ContentInset, 22, Theme::ContentInset, 24);
    root->setSpacing(16);

    auto *header = new QHBoxLayout;
    auto *heading = new QVBoxLayout;
    auto *title = new QLabel(tr("Задания"));
    title->setObjectName(QStringLiteral("PageTitle"));
    auto *subtitle = new QLabel(tr("Очередь операций склада. Выполнение подтверждается на сервере."));
    subtitle->setObjectName(QStringLiteral("PageSubtitle"));
    heading->addWidget(title);
    heading->addWidget(subtitle);
    heading->setSpacing(3);

    m_filter = new QComboBox;
    m_filter->addItem(tr("Все задания"), QString());
    m_filter->addItem(tr("Новые"), taskStatusKey(TaskStatus::New));
    m_filter->addItem(tr("Выполненные"), taskStatusKey(TaskStatus::Done));
    m_filter->addItem(tr("Отменённые"), taskStatusKey(TaskStatus::Cancelled));

    m_refresh = new QPushButton(tr("Обновить"));
    m_refresh->setProperty("variant", QStringLiteral("secondary"));

    header->addLayout(heading);
    header->addStretch();
    header->addWidget(m_filter);
    header->addWidget(m_refresh);
    root->addLayout(header);

    auto *card = new QFrame;
    card->setObjectName(QStringLiteral("Card"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 18, 18, 18);
    cardLayout->setSpacing(12);

    auto *cardHeader = new QHBoxLayout;
    auto *cardTitle = new QLabel(tr("Очередь заданий"));
    cardTitle->setObjectName(QStringLiteral("SectionTitle"));
    m_count = new QLabel(tr("Заданий: 0"));
    m_count->setObjectName(QStringLiteral("Muted"));
    cardHeader->addWidget(cardTitle);
    cardHeader->addStretch();
    cardHeader->addWidget(m_count);

    m_tasks = new QTableView;
    m_tasks->setObjectName(QStringLiteral("TasksTable"));
    m_tasks->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tasks->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tasks->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tasks->setAlternatingRowColors(true);
    m_tasks->setSortingEnabled(false);
    m_tasks->verticalHeader()->hide();
    m_tasks->horizontalHeader()->setHighlightSections(false);
    m_tasks->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

    auto *footer = new QHBoxLayout;
    auto *hint = new QLabel(tr("Для отбора при подтверждении потребуется штрихкод товара."));
    hint->setObjectName(QStringLiteral("Muted"));
    m_cancel = new QPushButton(tr("Отменить"));
    m_cancel->setProperty("variant", QStringLiteral("danger"));
    m_cancel->setEnabled(false);
    m_confirm = new QPushButton(tr("Подтвердить"));
    m_confirm->setEnabled(false);
    footer->addWidget(hint, 1);
    footer->addWidget(m_cancel);
    footer->addWidget(m_confirm);

    cardLayout->addLayout(cardHeader);
    cardLayout->addWidget(m_tasks, 1);
    cardLayout->addLayout(footer);
    root->addWidget(card, 1);

    connect(m_filter, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        updateActions();
        emit filterChanged(statusFilterKey());
    });
    connect(m_refresh, &QPushButton::clicked, this, [this] {
        emit refreshRequested(statusFilterKey());
    });
    connect(m_confirm, &QPushButton::clicked, this, [this] {
        const Task task = selectedTask();
        if (!task.id.isEmpty())
            emit confirmRequested(task.id);
    });
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        const Task task = selectedTask();
        if (!task.id.isEmpty())
            emit cancelRequested(task.id);
    });
}

void TasksPage::setTasksModel(TaskTableModel *model)
{
    m_model = model;
    m_tasks->setModel(model);
    if (model) {
        if (model->columnCount() > 2)
            m_tasks->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        connect(m_tasks->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
                [this] { updateActions(); });
    }
    updateActions();
}

void TasksPage::setTaskCount(int count)
{
    m_count->setText(tr("Заданий: %1").arg(count));
}

QString TasksPage::statusFilterKey() const
{
    return m_filter->currentData().toString();
}

QString TasksPage::selectedTaskId() const
{
    const Task task = selectedTask();
    return task.id;
}

bool TasksPage::selectTaskById(const QString &taskId)
{
    if (!m_model || taskId.isEmpty())
        return false;
    const int row = m_model->rowForId(taskId);
    if (row < 0)
        return false;
    const QModelIndex index = m_model->index(row, 0);
    m_tasks->setCurrentIndex(index);
    m_tasks->selectRow(row);
    updateActions();
    return true;
}

void TasksPage::refreshActions()
{
    updateActions();
}

Task TasksPage::selectedTask() const
{
    if (!m_model)
        return {};
    const QModelIndex index = m_tasks->currentIndex();
    return index.isValid() ? m_model->taskAt(index.row()) : Task();
}

void TasksPage::updateActions()
{
    const Task task = selectedTask();
    const bool isNew = !task.id.isEmpty() && task.status == TaskStatus::New;
    m_confirm->setEnabled(isNew);
    m_cancel->setEnabled(isNew);
}
