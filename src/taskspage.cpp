#include "taskspage.h"
#include "domain.h"
#include "models.h"
#include "ui_taskspage.h"

#include <QComboBox>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QPushButton>
#include <QTableView>

TasksPage::TasksPage(QWidget *parent)
    : QWidget(parent)
{
    Ui::TasksPage ui;
    ui.setupUi(this);
    m_filter = ui.statusFilter;
    m_count = ui.taskCount;
    m_tasks = ui.TasksTable;
    m_delete = ui.deleteButton;
    m_cancel = ui.cancelButton;
    m_confirm = ui.confirmButton;

    m_filter->addItem(tr("Все задания"), QString());
    m_filter->addItem(tr("Новые"), taskStatusKey(TaskStatus::New));
    m_filter->addItem(tr("Выполненные"), taskStatusKey(TaskStatus::Done));
    m_filter->addItem(tr("Отменённые"), taskStatusKey(TaskStatus::Cancelled));
    m_tasks->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

    connect(m_filter, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        updateActions();
        emit filterChanged(statusFilterKey());
    });
    connect(m_confirm, &QPushButton::clicked, this, [this] {
        const QString id = selectedTaskId();
        if (!id.isEmpty())
            emit confirmRequested(id);
    });
    connect(m_delete, &QPushButton::clicked, this, [this] {
        const QString id = selectedTaskId();
        if (!id.isEmpty())
            emit deleteRequested(id);
    });
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        const QString id = selectedTaskId();
        if (!id.isEmpty())
            emit cancelRequested(id);
    });
}

void TasksPage::setTasksModel(TaskTableModel *model)
{
    setSortableTableModel(m_tasks, model);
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
    return m_tasks->currentIndex().data(ModelRoles::IdRole).toString();
}

bool TasksPage::selectTaskById(const QString &taskId)
{
    const auto *model = m_tasks->model();
    if (!model || taskId.isEmpty())
        return false;
    const auto matches = model->match(model->index(0, 0), ModelRoles::IdRole, taskId, 1, Qt::MatchExactly);
    if (matches.isEmpty())
        return false;
    const QModelIndex index = matches.first();
    m_tasks->setCurrentIndex(index);
    m_tasks->selectRow(index.row());
    updateActions();
    return true;
}

void TasksPage::refreshActions()
{
    updateActions();
}

void TasksPage::updateActions()
{
    const QModelIndex current = m_tasks->currentIndex();
    const bool hasTask = !selectedTaskId().isEmpty();
    const bool isNew = hasTask && current.data(ModelRoles::StatusRole).toInt() == int(TaskStatus::New);
    m_confirm->setEnabled(isNew);
    m_cancel->setEnabled(isNew);
    m_delete->setEnabled(hasTask);
}
