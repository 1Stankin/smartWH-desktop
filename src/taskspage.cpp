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
    connect(ui.refreshButton, &QPushButton::clicked, this, [this] {
        emit refreshRequested(statusFilterKey());
    });
    connect(m_confirm, &QPushButton::clicked, this, [this] {
        const Task task = selectedTask();
        if (!task.id.isEmpty())
            emit confirmRequested(task.id);
    });
    connect(m_delete, &QPushButton::clicked, this, [this] {
        const Task task = selectedTask();
        if (!task.id.isEmpty())
            emit deleteRequested(task.id);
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
    m_delete->setEnabled(!task.id.isEmpty());
}
