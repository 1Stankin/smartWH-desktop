#pragma once

#include "types.h"

#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QTableView;
class TaskTableModel;

class TasksPage : public QWidget
{
    Q_OBJECT

public:
    explicit TasksPage(QWidget *parent = nullptr);

    void setTasksModel(TaskTableModel *model);
    void setTaskCount(int count);
    QString statusFilterKey() const;
    QString selectedTaskId() const;
    bool selectTaskById(const QString &taskId);
    void refreshActions();

signals:
    void filterChanged(const QString &statusKey);
    void refreshRequested(const QString &statusKey);
    void confirmRequested(const QString &taskId);
    void deleteRequested(const QString &taskId);
    void cancelRequested(const QString &taskId);

private:
    Task selectedTask() const;
    void updateActions();

    QComboBox *m_filter = nullptr;
    QTableView *m_tasks = nullptr;
    TaskTableModel *m_model = nullptr;
    QLabel *m_count = nullptr;
    QPushButton *m_confirm = nullptr;
    QPushButton *m_delete = nullptr;
    QPushButton *m_cancel = nullptr;
};
