#pragma once

#include "connectionstatus.h"

#include <QPixmap>
#include <QPushButton>
#include <QWidget>

#include <memory>

namespace Ui { class HomePage; }
class LogTableModel;

class MetricButton : public QPushButton
{
public:
    explicit MetricButton(QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
};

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
    explicit HomePage(LogTableModel *log, QWidget *parent = nullptr);
    ~HomePage() override;

    void setMetrics(int products, int cells, int occupied, int newTasks, int operations,
                    int units, int capacity);
    void setServerAddress(const QString &address);
    void setConnectionState(ConnectionStatus status);

signals:
    void productsRequested();
    void mapRequested();
    void tasksRequested();
    void journalRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void updateIcons();
    void updateConnectionToolTip();

    std::unique_ptr<Ui::HomePage> m_ui;
    QPixmap m_tile;
    QString m_serverAddress;
};
