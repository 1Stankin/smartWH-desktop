#include "warehouselayout.h"

#include <QCollator>
#include <QHash>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

constexpr qreal kCellW = 0.37;
constexpr qreal kCellH = 0.34;
constexpr qreal kCellGapX = 0.055;
constexpr qreal kCellGapY = 0.055;
constexpr qreal kCenterSpine = 0.08;
constexpr qreal kBankGapX = 0.92;
constexpr qreal kBankGapY = 1.12;
constexpr qreal kRoomMarginX = 0.72;
constexpr qreal kRoomMarginY = 0.72;

bool naturalLess(const QString &left, const QString &right)
{
    static QCollator collator;
    static bool initialized = false;
    if (!initialized) {
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        initialized = true;
    }
    return collator.compare(left, right) < 0;
}

int ceilDiv(int value, int divisor)
{
    return (value + divisor - 1) / divisor;
}

QVector<QVector<int>> splitBalanced(const QVector<int> &indexes, int parts)
{
    QVector<QVector<int>> result;
    const int count = indexes.size();
    parts = qBound(1, parts, qMax(1, count));
    if (count == 0)
        return result;

    const int base = count / parts;
    const int remainder = count % parts;
    int start = 0;
    for (int part = 0; part < parts; ++part) {
        const int size = base + (part < remainder ? 1 : 0);
        QVector<int> chunk;
        chunk.reserve(size);
        for (int i = 0; i < size; ++i)
            chunk.append(indexes.at(start + i));
        result.append(chunk);
        start += size;
    }
    return result;
}

QVector<int> allocateBanks(const QVector<int> &groupSizes, int targetCellsPerBank)
{
    const int groupCount = groupSizes.size();
    if (groupCount == 0)
        return {};

    const int totalCells = std::accumulate(groupSizes.begin(), groupSizes.end(), 0);
    const int totalBanks = qMax(groupCount, ceilDiv(totalCells, qMax(2, targetCellsPerBank)));
    QVector<int> allocation(groupCount, 1);
    int remaining = totalBanks - groupCount;
    if (remaining <= 0)
        return allocation;

    int weightTotal = 0;
    for (int size : groupSizes)
        weightTotal += size;
    if (weightTotal <= 0)
        weightTotal = groupCount;

    QVector<double> quotas(groupCount, 0.0);
    QVector<int> floors(groupCount, 0);
    for (int i = 0; i < groupCount; ++i) {
        quotas[i] = double(remaining) * groupSizes.at(i) / weightTotal;
        floors[i] = int(std::floor(quotas.at(i)));
        allocation[i] += floors.at(i);
    }

    int left = remaining - std::accumulate(floors.begin(), floors.end(), 0);
    QVector<int> order;
    for (int i = 0; i < groupCount; ++i)
        order.append(i);
    std::sort(order.begin(), order.end(), [&](int leftIndex, int rightIndex) {
        const double leftFraction = quotas.at(leftIndex) - floors.at(leftIndex);
        const double rightFraction = quotas.at(rightIndex) - floors.at(rightIndex);
        if (!qFuzzyCompare(leftFraction + 1.0, rightFraction + 1.0))
            return leftFraction > rightFraction;
        if (groupSizes.at(leftIndex) != groupSizes.at(rightIndex))
            return groupSizes.at(leftIndex) > groupSizes.at(rightIndex);
        return leftIndex < rightIndex;
    });
    for (int i = 0; i < left && i < order.size(); ++i)
        allocation[order.at(i)] += 1;
    return allocation;
}

QPolygonF roomPolygon(qreal x0, qreal y0, qreal x1, qreal y1)
{
    const qreal width = x1 - x0;
    const qreal notch = qBound<qreal>(0.25, width * 0.07, 0.55);
    QPolygonF polygon;
    polygon << QPointF(x0, y0 + 0.22)
            << QPointF(x0 + 0.28, y0 + 0.22)
            << QPointF(x0 + 0.28, y0)
            << QPointF(x0 + width * 0.47, y0)
            << QPointF(x0 + width * 0.47, y0 - 0.13)
            << QPointF(x0 + width * 0.47 + notch, y0 - 0.13)
            << QPointF(x0 + width * 0.47 + notch, y0)
            << QPointF(x1 - 0.28, y0)
            << QPointF(x1 - 0.28, y0 + 0.18)
            << QPointF(x1, y0 + 0.18)
            << QPointF(x1, y1 - 0.25)
            << QPointF(x1 - 0.24, y1 - 0.25)
            << QPointF(x1 - 0.24, y1)
            << QPointF(x1 - width * 0.43, y1)
            << QPointF(x1 - width * 0.43, y1 + 0.14)
            << QPointF(x1 - width * 0.43 - notch, y1 + 0.14)
            << QPointF(x1 - width * 0.43 - notch, y1)
            << QPointF(x0 + 0.22, y1)
            << QPointF(x0 + 0.22, y1 - 0.22)
            << QPointF(x0, y1 - 0.22);
    return polygon;
}

struct TemporaryRack {
    QString rack;
    QList<WarehouseCell> cells;
};

struct TemporaryGroup {
    QString zone;
    QString aisle;
    QVector<TemporaryRack> racks;
};

QString normalizedZone(const WarehouseCell &cell)
{
    return cell.zone.isEmpty() ? QStringLiteral("—") : cell.zone;
}

QString normalizedAisle(const WarehouseCell &cell)
{
    return cell.aisle > 0 ? QString::number(cell.aisle) : QStringLiteral("—");
}

QString rackKey(const WarehouseCell &cell)
{
    if (cell.column > 0)
        return QString::number(cell.column);
    const QStringList parts = cell.address.split(QLatin1Char('-'));
    return parts.isEmpty() ? cell.address : parts.last();
}

}

const LayoutRack *MapLayout::rackAtPoint(const QPointF &point) const
{
    for (const LayoutBank &bank : banks) {
        if (!bank.rect.contains(point))
            continue;
        for (const LayoutRack &rack : bank.racks) {
            if (rack.rect.contains(point))
                return &rack;
        }
    }
    return nullptr;
}

MapLayout WarehouseLayoutEngine::build(const WarehouseMap &map,
                                       int targetCellsPerBank,
                                       int banksPerRow)
{
    MapLayout layout;
    QVector<TemporaryGroup> groups;
    QHash<QString, int> groupLookup;
    QHash<QString, int> rackLookup;

    for (const WarehouseZone &zone : map.zones) {
        for (const WarehouseCell &cell : zone.cells) {
            if (!cell.isValid())
                continue;
            const QString zoneName = normalizedZone(cell);
            const QString aisleName = normalizedAisle(cell);
            const QString rackName = rackKey(cell);
            const QString groupKey = zoneName + QChar(0x1f) + aisleName;

            int groupIndex = groupLookup.value(groupKey, -1);
            if (groupIndex < 0) {
                TemporaryGroup group;
                group.zone = zoneName;
                group.aisle = aisleName;
                groups.append(group);
                groupIndex = groups.size() - 1;
                groupLookup.insert(groupKey, groupIndex);
            }

            TemporaryGroup &group = groups[groupIndex];
            const QString rackLookupKey = groupKey + QChar(0x1f) + rackName;
            int rackIndex = rackLookup.value(rackLookupKey, -1);
            if (rackIndex < 0) {
                TemporaryRack rack;
                rack.rack = rackName;
                group.racks.append(rack);
                rackIndex = group.racks.size() - 1;
                rackLookup.insert(rackLookupKey, rackIndex);
            }
            group.racks[rackIndex].cells.append(cell);
        }
    }

    std::sort(groups.begin(), groups.end(), [](const TemporaryGroup &left,
                                                const TemporaryGroup &right) {
        if (left.zone != right.zone)
            return naturalLess(left.zone, right.zone);
        return naturalLess(left.aisle, right.aisle);
    });
    for (TemporaryGroup &group : groups) {
        std::sort(group.racks.begin(), group.racks.end(),
                  [](const TemporaryRack &left, const TemporaryRack &right) {
                      return naturalLess(left.rack, right.rack);
                  });
    }
    if (groups.isEmpty())
        return layout;

    QVector<int> groupSizes;
    groupSizes.reserve(groups.size());
    for (const TemporaryGroup &group : groups)
        groupSizes.append(group.racks.size());
    const QVector<int> allocations = allocateBanks(groupSizes, targetCellsPerBank);

    QVector<LayoutBank> banks;
    for (int groupIndex = 0; groupIndex < groups.size(); ++groupIndex) {
        const TemporaryGroup &group = groups.at(groupIndex);
        QVector<int> indexes;
        for (int i = 0; i < group.racks.size(); ++i)
            indexes.append(i);
        const QVector<QVector<int>> chunks = splitBalanced(indexes, allocations.at(groupIndex));
        for (int chunkIndex = 0; chunkIndex < chunks.size(); ++chunkIndex) {
            LayoutBank bank;
            bank.zone = group.zone;
            bank.aisle = group.aisle;
            bank.index = chunkIndex + 1;
            for (int rackIndex : chunks.at(chunkIndex)) {
                const TemporaryRack &temporary = group.racks.at(rackIndex);
                LayoutRack rack;
                rack.zone = group.zone;
                rack.aisle = group.aisle;
                rack.rack = temporary.rack;
                rack.cells = temporary.cells;
                std::sort(rack.cells.begin(), rack.cells.end(),
                          [](const WarehouseCell &left, const WarehouseCell &right) {
                              if (left.row != right.row)
                                  return left.row < right.row;
                              return naturalLess(left.address, right.address);
                          });
                rack.primary = rack.cells.first();
                for (const WarehouseCell &cell : rack.cells) {
                    rack.addresses.append(cell.address);
                    rack.totalUnits += cell.total;
                    rack.capacity += cell.capacity;
                }
                std::sort(rack.addresses.begin(), rack.addresses.end(), naturalLess);
                rack.fillPercent = rack.capacity > 0
                    ? qBound(0, qRound(double(rack.totalUnits) * 100.0 / rack.capacity), 100)
                    : 0;
                bank.racks.append(rack);
            }
            banks.append(bank);
        }
    }
    if (banks.isEmpty())
        return layout;

    const int columns = qBound(1, banksPerRow, banks.size());
    QVector<QVector<int>> bankRows;
    for (int start = 0; start < banks.size(); start += columns) {
        QVector<int> row;
        for (int i = start; i < qMin(start + columns, banks.size()); ++i)
            row.append(i);
        bankRows.append(row);
    }

    const qreal bankWidth = kCellW * 2 + kCellGapX + kCenterSpine;
    QVector<qreal> rowHeights;
    for (const QVector<int> &row : bankRows) {
        qreal height = 0;
        for (int bankIndex : row) {
            const int rows = ceilDiv(banks.at(bankIndex).racks.size(), 2);
            const qreal current = rows * kCellH + qMax(0, rows - 1) * kCellGapY;
            height = qMax(height, current);
        }
        rowHeights.append(height);
    }

    const qreal totalWidth = columns * bankWidth
        + qMax(0, columns - 1) * kBankGapX + kRoomMarginX * 2;
    qreal totalHeight = kRoomMarginY * 2;
    for (qreal height : rowHeights)
        totalHeight += height;
    totalHeight += qMax(0, rowHeights.size() - 1) * kBankGapY;

    const qreal x0 = -0.10;
    const qreal y0 = -0.15;
    const qreal x1 = totalWidth + 0.10;
    const qreal y1 = totalHeight + 0.15;
    layout.room = roomPolygon(x0, y0, x1, y1);
    layout.bounds = QRectF(QPointF(x0 - 0.15, y0 - 0.15),
                           QPointF(x1 + 0.15, y1 + 0.15)).normalized();

    qreal currentY = kRoomMarginY;
    for (int rowIndex = 0; rowIndex < bankRows.size(); ++rowIndex) {
        const qreal rowHeight = rowHeights.at(rowIndex);
        const qreal yCenter = currentY + rowHeight / 2.0;

        for (int columnIndex = 0; columnIndex < bankRows.at(rowIndex).size(); ++columnIndex) {
            const int bankIndex = bankRows.at(rowIndex).at(columnIndex);
            LayoutBank &bank = banks[bankIndex];
            const qreal x = kRoomMarginX + columnIndex * (bankWidth + kBankGapX);
            const int rows = ceilDiv(bank.racks.size(), 2);
            const qreal bankHeight = rows * kCellH + qMax(0, rows - 1) * kCellGapY;
            const qreal yTop = yCenter - bankHeight / 2.0;
            bank.height = bankHeight;
            bank.rect = QRectF(x, yTop, bankWidth, bankHeight);
            bank.spine = QRectF(x + kCellW + kCellGapX / 2.0, yTop - 0.04,
                                kCenterSpine, bankHeight + 0.08);

            for (int rackIndex = 0; rackIndex < bank.racks.size(); ++rackIndex) {
                LayoutRack &rack = bank.racks[rackIndex];
                const int cellColumn = rackIndex % 2;
                const int cellRow = rackIndex / 2;
                const qreal cellX = x
                    + cellColumn * (kCellW + kCellGapX + kCenterSpine / 2.0);
                const qreal cellY = yTop + cellRow * (kCellH + kCellGapY);
                rack.rect = QRectF(cellX, cellY, kCellW, kCellH);
            }
        }

        for (int columnIndex = 0; columnIndex + 1 < bankRows.at(rowIndex).size(); ++columnIndex) {
            const qreal x = kRoomMarginX + columnIndex * (bankWidth + kBankGapX)
                + bankWidth + 0.12;
            layout.aisles.append(QRectF(x, currentY - 0.08,
                                        qMax<qreal>(0.1, kBankGapX - 0.24),
                                        rowHeight + 0.16));
        }
        currentY += rowHeight + kBankGapY;
    }

    struct GroupPosition {
        qreal centerX = 0;
        int count = 0;
        qreal topY = 0;
        bool initialized = false;
    };
    QHash<QString, GroupPosition> positions;
    for (const LayoutBank &bank : banks) {
        const QString key = bank.zone + QLatin1Char('\n') + bank.aisle;
        GroupPosition &position = positions[key];
        position.centerX += bank.rect.center().x();
        position.count += 1;
        const qreal top = bank.rect.top();
        position.topY = position.initialized ? qMin(position.topY, top) : top;
        position.initialized = true;
    }
    for (auto it = positions.constBegin(); it != positions.constEnd(); ++it) {
        const QStringList parts = it.key().split(QLatin1Char('\n'));
        LayoutLabel label;
        label.zone = parts.value(0);
        label.aisle = parts.value(1);
        label.anchor = QPointF(it.value().centerX / it.value().count,
                               it.value().topY - 0.20);
        layout.labels.append(label);
    }
    std::sort(layout.labels.begin(), layout.labels.end(),
              [](const LayoutLabel &left, const LayoutLabel &right) {
                  if (left.zone != right.zone)
                      return naturalLess(left.zone, right.zone);
                  return naturalLess(left.aisle, right.aisle);
              });
    layout.banks = banks;
    return layout;
}
