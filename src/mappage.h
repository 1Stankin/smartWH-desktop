#pragma once

#include "types.h"
#include "warehouselayout.h"

#include <QHash>
#include <QPointF>
#include <QWidget>

#include <memory>

namespace Ui { class MapPage; }

class WarehouseMapModel;
class QTransform;

class WarehouseMapWidget : public QWidget
{
    Q_OBJECT

public:
    explicit WarehouseMapWidget(QWidget *parent = nullptr);

    void setModel(WarehouseMapModel *model);
    void setSelectedAddress(const QString &address);
    void clearSelection();
    bool focusAddress(const QString &address);
    void zoomIn();
    void zoomOut();
    void resetView();

    QSize sizeHint() const override;

signals:
    void cellClicked(const QString &address);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void rebuildLayout();
    qreal fitScale() const;
    QTransform viewTransform() const;
    void zoomAt(qreal zoom, const QPointF &anchor);
    void setViewCenter(const QPointF &center);
    const LayoutRack *rackAtPosition(const QPointF &position) const;
    QString addressForRack(const LayoutRack *rack) const;

    WarehouseMapModel *m_model = nullptr;
    MapLayout m_layout;
    QString m_selectedAddress;
    QString m_hoveredAddress;
    qreal m_zoom = 1.0;
    QPointF m_viewCenter;
    QPointF m_pressPosition;
    QPointF m_dragOrigin;
    bool m_mousePressed = false;
    bool m_dragging = false;
};

class MapPage : public QWidget
{
    Q_OBJECT

public:
    explicit MapPage(QWidget *parent = nullptr);
    ~MapPage() override;

    void setMapModel(WarehouseMapModel *model);
    void setCatalog(const QList<Product> &products);
    QString selectedSku() const { return m_selectedSku; }
    void setSelectedCell(const WarehouseCell &cell);
    void clearSelection();
    void setSummary(int cells, int occupied);
    void setBusy(bool busy);

signals:
    void cellSelected(const QString &address);
    void placeRequested();
    void moveRequested();
    void pickRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateDetails();
    void updateLegendStyles();
    void findAddress();
    void updateProductLocations();
    void selectLocation(int index);
    void updateActions();
    QString m_selectedSku;

    WarehouseMapModel *m_model = nullptr;
    QHash<QString, Product> m_catalog;
    QString m_productQuery;

    std::unique_ptr<Ui::MapPage> m_ui;
    WarehouseCell m_cell;
};
