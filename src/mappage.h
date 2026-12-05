#pragma once

#include "types.h"
#include "warehouselayout.h"

#include <QPointF>
#include <QWidget>

class QLabel;
class QListWidget;
class QPushButton;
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

    WarehouseMapWidget *m_map = nullptr;
    QLabel *m_mapSummary = nullptr;
    QLabel *m_cellCode = nullptr;
    QLabel *m_cellMeta = nullptr;
    QLabel *m_total = nullptr;
    QLabel *m_positions = nullptr;
    QLabel *m_capacity = nullptr;
    QLabel *m_fill = nullptr;
    QLabel *m_hint = nullptr;
    QLabel *m_legendFree = nullptr;
    QLabel *m_legendLow = nullptr;
    QLabel *m_legendMid = nullptr;
    QLabel *m_legendHigh = nullptr;
    QListWidget *m_products = nullptr;
    QPushButton *m_refresh = nullptr;
    QPushButton *m_place = nullptr;
    QPushButton *m_move = nullptr;
    QPushButton *m_pick = nullptr;
    WarehouseCell m_cell;
};
