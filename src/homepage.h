#pragma once

#include "types.h"

#include <QWidget>

class QLabel;
class QTableWidget;

class HomePage : public QWidget
{
    Q_OBJECT

public:
    explicit HomePage(QWidget *parent = nullptr);

    void setMetrics(int products, int cells, int occupied, int newTasks, int operations);
    void setRecentOperations(const QList<LogEntry> &entries);
    void setConnectionState(bool online);

signals:
    void productsRequested();
    void mapRequested();
    void tasksRequested();
    void journalRequested();

private:
    void updateIcons();

    QLabel *m_productsValue = nullptr;
    QLabel *m_cellsValue = nullptr;
    QLabel *m_tasksValue = nullptr;
    QLabel *m_operationsValue = nullptr;
    QLabel *m_statusTitle = nullptr;
    QLabel *m_statusSubtitle = nullptr;
    QLabel *m_statusDot = nullptr;
    QTableWidget *m_recent = nullptr;
    QLabel *m_recentEmpty = nullptr;
    QList<QLabel *> m_metricIcons;
};
