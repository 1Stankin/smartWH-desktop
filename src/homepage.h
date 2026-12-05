#pragma once

#include "types.h"

#include <QPixmap>
#include <QWidget>

class QLabel;
class QTableWidget;

class WarehouseFillChart : public QWidget
{
public:
    explicit WarehouseFillChart(QWidget *parent = nullptr);

    void setData(int units, int capacity);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_units = 0;
    int m_capacity = 0;
};

class HomePage : public QWidget
{
    Q_OBJECT

public:
    explicit HomePage(QWidget *parent = nullptr);

    void setMetrics(int products, int cells, int occupied, int newTasks, int operations,
                    int units, int capacity);
    void setRecentOperations(const QList<LogEntry> &entries);
    void setConnectionState(bool online);

signals:
    void journalRequested();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void updateIcons();

    QLabel *m_productsValue = nullptr;
    QLabel *m_cellsValue = nullptr;
    QLabel *m_tasksValue = nullptr;
    QLabel *m_operationsValue = nullptr;
    QLabel *m_fillCaption = nullptr;
    WarehouseFillChart *m_fillChart = nullptr;
    QLabel *m_statusTitle = nullptr;
    QLabel *m_statusSubtitle = nullptr;
    QLabel *m_statusDot = nullptr;
    QTableWidget *m_recent = nullptr;
    QLabel *m_recentEmpty = nullptr;
    QPixmap m_tile;
    QList<QLabel *> m_metricIcons;
};
