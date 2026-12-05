#pragma once

#include "types.h"

#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QStringList>
#include <QVector>

struct LayoutRack {
    QString zone;
    QString aisle;
    QString rack;
    QList<WarehouseCell> cells;
    QStringList addresses;
    WarehouseCell primary;
    int totalUnits = 0;
    int capacity = 0;
    int fillPercent = 0;
    QRectF rect;
};

struct LayoutBank {
    QString zone;
    QString aisle;
    int index = 0;
    QVector<LayoutRack> racks;
    QRectF rect;
    QRectF spine;
    qreal height = 0;
};

struct LayoutLabel {
    QString zone;
    QString aisle;
    QPointF anchor;
    qreal maxWidth = 0;
};

struct MapLayout {
    QVector<LayoutBank> banks;
    QVector<LayoutLabel> labels;
    QVector<QRectF> aisles;
    QPolygonF room;
    QRectF bounds;

    bool isValid() const { return !banks.isEmpty(); }
    const LayoutRack *rackAtPoint(const QPointF &point) const;
};

class WarehouseLayoutEngine
{
public:
    static MapLayout build(const WarehouseMap &map,
                           int targetCellsPerBank = 8,
                           int banksPerRow = 5);
};
