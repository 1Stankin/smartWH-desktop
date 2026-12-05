#pragma once

#include "types.h"

#include <QPixmap>
#include <QWidget>

#include <memory>

namespace Ui { class HomePage; }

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
    ~HomePage() override;

    void setMetrics(int products, int cells, int occupied, int newTasks, int operations,
                    int units, int capacity);
    void setRecentOperations(const QList<LogEntry> &entries);
    void setConnectionState(bool online);
    void setImportBusy(bool busy);

signals:
    void refreshRequested();
    void importDatasetRequested();
    void journalRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void updateIcons();

    std::unique_ptr<Ui::HomePage> m_ui;
    QPixmap m_tile;
};
