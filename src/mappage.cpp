#include "mappage.h"
#include "models.h"
#include "theme.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <QVector>

namespace {

struct ZoneLayout {
    const WarehouseZone *zone = nullptr;
    QRectF title;
    QRectF grid;
    qreal cell = 0;
};

QVector<ZoneLayout> buildLayouts(const WarehouseMap &map, const QSize &size)
{
    QVector<ZoneLayout> layouts;
    if (!map.isValid())
        return layouts;

    const qreal left = 54.0;
    const qreal right = 18.0;
    const qreal top = 14.0;
    const qreal bottom = 14.0;
    const qreal gap = 20.0;
    const qreal titleHeight = 24.0;
    const qreal columnLabelHeight = 18.0;

    int maxColumns = 0;
    int totalRows = 0;
    for (const WarehouseZone &zone : map.zones) {
        maxColumns = qMax(maxColumns, zone.columns);
        totalRows += zone.rows;
    }
    if (maxColumns <= 0 || totalRows <= 0)
        return layouts;

    const qreal availableWidth = size.width() - left - right;
    const qreal availableHeight = size.height() - top - bottom
        - map.zones.size() * (titleHeight + columnLabelHeight + gap);
    const qreal cell = qBound<qreal>(
        24.0, qMin(availableWidth / maxColumns, availableHeight / totalRows), 64.0);

    qreal contentHeight = 0;
    for (const WarehouseZone &zone : map.zones)
        contentHeight += titleHeight + columnLabelHeight + zone.rows * cell + gap;

    qreal y = top + qMax<qreal>(0, (size.height() - top - bottom - contentHeight) / 2.0);
    for (const WarehouseZone &zone : map.zones) {
        ZoneLayout layout;
        layout.zone = &zone;
        layout.cell = cell;
        layout.title = QRectF(left, y, size.width() - left - right, titleHeight);
        y += titleHeight + columnLabelHeight;
        layout.grid = QRectF(left, y, zone.columns * cell, zone.rows * cell);
        layouts.append(layout);
        y += zone.rows * cell + gap;
    }
    return layouts;
}

}

WarehouseMapWidget::WarehouseMapWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(480, 360);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void WarehouseMapWidget::setModel(WarehouseMapModel *model)
{
    if (m_model)
        disconnect(m_model, nullptr, this, nullptr);
    m_model = model;
    if (m_model)
        connect(m_model, &WarehouseMapModel::mapChanged, this, [this] { update(); });
    update();
}

void WarehouseMapWidget::setSelectedAddress(const QString &address)
{
    m_selectedAddress = address;
    update();
}

void WarehouseMapWidget::clearSelection()
{
    m_selectedAddress.clear();
    m_hoveredAddress.clear();
    update();
}

QSize WarehouseMapWidget::sizeHint() const
{
    return QSize(820, 500);
}

void WarehouseMapWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);

    const WarehouseMap map = m_model ? m_model->map() : WarehouseMap();
    if (!map.isValid()) {
        painter.setPen(Theme::instance().color(Theme::Role::Muted));
        painter.drawText(rect(), Qt::AlignCenter, tr("Состояние склада не загружено"));
        return;
    }

    const QVector<ZoneLayout> layouts = buildLayouts(map, size());
    for (const ZoneLayout &layout : layouts) {
        if (!layout.zone)
            continue;

        QFont titleFont = font();
        titleFont.setPointSizeF(10.5);
        titleFont.setBold(true);
        painter.setFont(titleFont);
        painter.setPen(Theme::instance().color(Theme::Role::Text));
        painter.drawText(layout.title, Qt::AlignLeft | Qt::AlignVCenter,
                         tr("Зона %1").arg(layout.zone->name));

        QFont metaFont = font();
        metaFont.setPointSizeF(8.0);
        painter.setFont(metaFont);
        painter.setPen(Theme::instance().color(Theme::Role::Muted));
        painter.drawText(layout.title, Qt::AlignRight | Qt::AlignVCenter,
                         QStringLiteral("%1 × %2").arg(layout.zone->rows).arg(layout.zone->columns));

        painter.setFont(metaFont);
        for (int column = 0; column < layout.zone->columns; ++column) {
            const QRectF label(layout.grid.left() + column * layout.cell,
                               layout.grid.top() - 18, layout.cell, 16);
            painter.drawText(label, Qt::AlignCenter, QString::number(column + 1));
        }
        for (int row = 0; row < layout.zone->rows; ++row) {
            const QRectF label(layout.grid.left() - 40, layout.grid.top() + row * layout.cell,
                               30, layout.cell);
            painter.drawText(label, Qt::AlignRight | Qt::AlignVCenter,
                             QString::number(row + 1));
        }

        for (const WarehouseCell &cell : layout.zone->cells) {
            if (cell.row <= 0 || cell.column <= 0)
                continue;
            const QRectF tile(layout.grid.left() + (cell.column - 1) * layout.cell + 2,
                              layout.grid.top() + (cell.row - 1) * layout.cell + 2,
                              layout.cell - 4, layout.cell - 4);

            const bool filled = cell.total > 0;
            const QColor fill = Theme::instance().color(
                filled ? Theme::Role::MapFilled : Theme::Role::MapEmpty);
            const QColor border = Theme::instance().color(
                filled ? Theme::Role::Accent : Theme::Role::MapBorder);
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(tile, 9, 9);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(border, 1.0));
            painter.drawRoundedRect(tile, 9, 9);

            QFont addressFont = font();
            addressFont.setPointSizeF(qBound(7.0, layout.cell / 7.5, 9.0));
            painter.setFont(addressFont);
            painter.setPen(Theme::instance().color(Theme::Role::MapText));
            painter.drawText(tile.adjusted(4, 5, -4, -4),
                             Qt::AlignHCenter | Qt::AlignTop, cell.address);

            if (filled) {
                QFont totalFont = font();
                totalFont.setPointSizeF(qBound(8.0, layout.cell / 6.0, 11.0));
                totalFont.setBold(true);
                painter.setFont(totalFont);
                painter.setPen(Theme::instance().color(Theme::Role::MapText));
                painter.drawText(tile.adjusted(4, 0, -4, -7),
                                 Qt::AlignHCenter | Qt::AlignBottom,
                                 tr("%1 ед.").arg(cell.total));
            }

            if (cell.address == m_selectedAddress) {
                painter.setBrush(Qt::NoBrush);
                painter.setPen(QPen(Theme::instance().color(Theme::Role::Text), 2.2));
                painter.drawRoundedRect(tile.adjusted(1, 1, -1, -1), 8, 8);
            } else if (cell.address == m_hoveredAddress) {
                painter.setBrush(QColor(Theme::instance().color(Theme::Role::Accent).red(),
                                        Theme::instance().color(Theme::Role::Accent).green(),
                                        Theme::instance().color(Theme::Role::Accent).blue(), 28));
                painter.setPen(Qt::NoPen);
                painter.drawRoundedRect(tile, 9, 9);
            }
        }
    }
}

void WarehouseMapWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPointF position = event->position();
#else
    const QPointF position = event->localPos();
#endif

    const QString address = cellAtPosition(position);
    if (address.isEmpty()) {
        QWidget::mousePressEvent(event);
        return;
    }
    setSelectedAddress(address);
    emit cellClicked(address);
}

void WarehouseMapWidget::mouseMoveEvent(QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPointF position = event->position();
#else
    const QPointF position = event->localPos();
#endif

    const QString address = cellAtPosition(position);
    if (address != m_hoveredAddress) {
        m_hoveredAddress = address;
        setCursor(address.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void WarehouseMapWidget::leaveEvent(QEvent *event)
{
    m_hoveredAddress.clear();
    setCursor(Qt::ArrowCursor);
    update();
    QWidget::leaveEvent(event);
}

QString WarehouseMapWidget::cellAtPosition(const QPointF &position) const
{
    if (!m_model)
        return {};
    const WarehouseMap map = m_model->map();
    const QVector<ZoneLayout> layouts = buildLayouts(map, size());
    for (const ZoneLayout &layout : layouts) {
        if (!layout.zone || !layout.grid.contains(position))
            continue;
        const int column = int((position.x() - layout.grid.left()) / layout.cell) + 1;
        const int row = int((position.y() - layout.grid.top()) / layout.cell) + 1;
        for (const WarehouseCell &cell : layout.zone->cells) {
            if (cell.row == row && cell.column == column)
                return cell.address;
        }
    }
    return {};
}

MapPage::MapPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 22, 28, 24);
    root->setSpacing(16);

    auto *header = new QHBoxLayout;
    auto *heading = new QVBoxLayout;
    auto *title = new QLabel(tr("Карта склада"));
    title->setObjectName(QStringLiteral("PageTitle"));
    auto *subtitle = new QLabel(tr("Выберите ячейку, чтобы посмотреть содержимое и создать операцию."));
    subtitle->setObjectName(QStringLiteral("PageSubtitle"));
    heading->addWidget(title);
    heading->addWidget(subtitle);
    heading->setSpacing(3);

    m_refresh = new QPushButton(tr("Обновить"));
    m_refresh->setProperty("variant", QStringLiteral("secondary"));

    header->addLayout(heading);
    header->addStretch();
    header->addWidget(m_refresh);
    root->addLayout(header);

    auto *content = new QHBoxLayout;
    content->setSpacing(16);

    auto *mapCard = new QFrame;
    mapCard->setObjectName(QStringLiteral("Card"));
    auto *mapLayout = new QVBoxLayout(mapCard);
    mapLayout->setContentsMargins(18, 18, 18, 18);
    mapLayout->setSpacing(10);

    auto *mapHeader = new QHBoxLayout;
    auto *mapTitle = new QLabel(tr("Схема хранения"));
    mapTitle->setObjectName(QStringLiteral("SectionTitle"));
    m_mapSummary = new QLabel(tr("Ячеек: —"));
    m_mapSummary->setObjectName(QStringLiteral("Muted"));
    mapHeader->addWidget(mapTitle);
    mapHeader->addStretch();
    mapHeader->addWidget(m_mapSummary);

    m_map = new WarehouseMapWidget;
    m_map->setObjectName(QStringLiteral("WarehouseMap"));

    auto *legend = new QHBoxLayout;
    legend->setSpacing(18);
    m_legendFilled = new QLabel(tr("● Занято"));
    m_legendEmpty = new QLabel(tr("● Свободно"));
    legend->addWidget(m_legendFilled);
    legend->addWidget(m_legendEmpty);
    legend->addStretch();

    mapLayout->addLayout(mapHeader);
    mapLayout->addWidget(m_map, 1);
    mapLayout->addLayout(legend);

    auto *detailsCard = new QFrame;
    detailsCard->setObjectName(QStringLiteral("Card"));
    detailsCard->setFixedWidth(320);
    auto *detailsLayout = new QVBoxLayout(detailsCard);
    detailsLayout->setContentsMargins(18, 18, 18, 18);
    detailsLayout->setSpacing(10);

    auto *detailsTitle = new QLabel(tr("Выбранная ячейка"));
    detailsTitle->setObjectName(QStringLiteral("SectionTitle"));
    m_cellCode = new QLabel(tr("—"));
    m_cellCode->setObjectName(QStringLiteral("CellCode"));
    m_cellMeta = new QLabel(tr("Нажмите на ячейку карты"));
    m_cellMeta->setObjectName(QStringLiteral("Muted"));
    m_cellMeta->setWordWrap(true);

    auto *detailsGrid = new QGridLayout;
    detailsGrid->setHorizontalSpacing(12);
    detailsGrid->setVerticalSpacing(7);
    auto *totalCaption = new QLabel(tr("Всего единиц"));
    totalCaption->setObjectName(QStringLiteral("Muted"));
    m_total = new QLabel(tr("—"));
    auto *positionsCaption = new QLabel(tr("Позиций"));
    positionsCaption->setObjectName(QStringLiteral("Muted"));
    m_positions = new QLabel(tr("—"));
    detailsGrid->addWidget(totalCaption, 0, 0);
    detailsGrid->addWidget(m_total, 0, 1, Qt::AlignRight);
    detailsGrid->addWidget(positionsCaption, 1, 0);
    detailsGrid->addWidget(m_positions, 1, 1, Qt::AlignRight);

    auto *productsTitle = new QLabel(tr("Содержимое"));
    productsTitle->setObjectName(QStringLiteral("Muted"));
    m_products = new QListWidget;
    m_products->setObjectName(QStringLiteral("CellProducts"));
    m_products->setSelectionMode(QAbstractItemView::NoSelection);
    m_products->setFocusPolicy(Qt::NoFocus);
    m_products->setMinimumHeight(120);

    m_hint = new QLabel(tr("Выберите ячейку на карте."));
    m_hint->setObjectName(QStringLiteral("Muted"));
    m_hint->setWordWrap(true);

    m_place = new QPushButton(tr("Разместить сюда"));
    m_place->setProperty("variant", QStringLiteral("secondary"));
    m_pick = new QPushButton(tr("Отобрать отсюда"));
    m_place->setEnabled(false);
    m_pick->setEnabled(false);

    detailsLayout->addWidget(detailsTitle);
    detailsLayout->addWidget(m_cellCode);
    detailsLayout->addWidget(m_cellMeta);
    detailsLayout->addLayout(detailsGrid);
    detailsLayout->addWidget(productsTitle);
    detailsLayout->addWidget(m_products, 1);
    detailsLayout->addWidget(m_hint);
    detailsLayout->addWidget(m_place);
    detailsLayout->addWidget(m_pick);

    content->addWidget(mapCard, 1);
    content->addWidget(detailsCard);
    root->addLayout(content, 1);

    connect(m_refresh, &QPushButton::clicked, this, &MapPage::refreshRequested);
    connect(m_place, &QPushButton::clicked, this, &MapPage::placeRequested);
    connect(m_pick, &QPushButton::clicked, this, &MapPage::pickRequested);
    connect(m_map, &WarehouseMapWidget::cellClicked, this, &MapPage::cellSelected);
    connect(&Theme::instance(), &Theme::changed, this, &MapPage::updateLegendStyles);

    updateLegendStyles();
}

void MapPage::setMapModel(WarehouseMapModel *model)
{
    m_map->setModel(model);
}

void MapPage::setSelectedCell(const WarehouseCell &cell)
{
    m_cell = cell;
    m_map->setSelectedAddress(cell.address);
    updateDetails();
}

void MapPage::clearSelection()
{
    m_cell = {};
    m_map->clearSelection();
    m_cellCode->setText(tr("—"));
    m_cellMeta->setText(tr("Нажмите на ячейку карты"));
    m_total->setText(tr("—"));
    m_positions->setText(tr("—"));
    m_products->clear();
    m_hint->setText(tr("Выберите ячейку на карте."));
    m_place->setEnabled(false);
    m_pick->setEnabled(false);
}

void MapPage::setSummary(int cells, int occupied)
{
    m_mapSummary->setText(tr("Ячеек: %1 · занято: %2").arg(cells).arg(occupied));
}

void MapPage::setBusy(bool busy)
{
    m_refresh->setEnabled(!busy);
    m_map->setEnabled(!busy);
}

void MapPage::updateDetails()
{
    if (!m_cell.isValid()) {
        clearSelection();
        return;
    }

    m_cellCode->setText(m_cell.address);
    m_cellMeta->setText(tr("Зона %1 · ряд %2, место %3")
                            .arg(m_cell.zone)
                            .arg(m_cell.row)
                            .arg(m_cell.column));
    m_total->setText(QString::number(m_cell.total));
    m_positions->setText(QString::number(m_cell.rows.size()));

    m_products->clear();
    if (m_cell.rows.isEmpty()) {
        m_hint->setText(tr("Ячейка пуста — можно разместить товар."));
    } else {
        for (const CellStock &row : m_cell.rows) {
            auto *item = new QListWidgetItem(
                tr("%1 — %2 шт.").arg(row.name).arg(row.quantity), m_products);
            item->setToolTip(QStringLiteral("%1 · %2").arg(row.sku, row.barcode));
        }
        m_hint->setText(tr("Можно отобрать позицию или добавить товар в ячейку."));
    }

    m_place->setEnabled(true);
    m_pick->setEnabled(m_cell.total > 0);
}

void MapPage::updateLegendStyles()
{
    const QColor accent = Theme::instance().color(Theme::Role::Accent);
    const QColor border = Theme::instance().color(Theme::Role::Muted);
    m_legendFilled->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(accent.name()));
    m_legendEmpty->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(border.name()));
    m_legendFilled->setText(tr("● Занято"));
    m_legendEmpty->setText(tr("● Свободно"));
}
