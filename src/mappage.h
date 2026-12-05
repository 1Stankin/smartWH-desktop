#pragma once

#include "types.h"
#include "warehouselayout.h"

#include <QPointF>
#include <QWidget>

#include <memory>

namespace Ui { class MapPage; }

class WarehouseMapModel;

class WarehouseMapWidget : public QWidget
{
    Q_OBJECT

public:
    explicit WarehouseMapWidget(QWidget *parent = nullptr);

    void setModel(WarehouseMapModel *model);
    void setSelectedAddress(const QString &address);
    void clearSelection();

    QSize sizeHint() const override;

signals:
    void cellClicked(const QString &address);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void rebuildLayout();
    QString cellAtPosition(const QPointF &position) const;

    WarehouseMapModel *m_model = nullptr;
    MapLayout m_layout;
    QString m_selectedAddress;
    QString m_hoveredAddress;
};

class MapPage : public QWidget
{
    Q_OBJECT

public:
    explicit MapPage(QWidget *parent = nullptr);
    ~MapPage() override;

    void setMapModel(WarehouseMapModel *model);
    void setSelectedCell(const WarehouseCell &cell);
    void clearSelection();
    void setSummary(int cells, int occupied);
    void setBusy(bool busy);

signals:
    void cellSelected(const QString &address);
    void placeRequested();
    void moveRequested();
    void pickRequested();
    void refreshRequested();

private:
    void updateDetails();
    void updateLegendStyles();

    std::unique_ptr<Ui::MapPage> m_ui;
    WarehouseCell m_cell;
};
