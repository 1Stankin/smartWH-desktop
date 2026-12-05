#include "mappage.h"
#include "domain.h"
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
#include <QToolTip>
#include <QVBoxLayout>
#include <QVector>

namespace {

struct ZoneLayout {
    const WarehouseZone *zone = nullptr;
    QRectF title;
    QRectF grid;
    qreal cellWidth = 0;
    qreal cellHeight = 0;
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
    const qreal cellWidth = qBound<qreal>(20.0, availableWidth / maxColumns, 48.0);
    const qreal cellHeight = qBound<qreal>(38.0, availableHeight / totalRows, 74.0);

    qreal contentHeight = 0;
    for (const WarehouseZone &zone : map.zones)
        contentHeight += titleHeight + columnLabelHeight + zone.rows * cellHeight + gap;

    qreal y = top + qMax<qreal>(0, (size.height() - top - bottom - contentHeight) / 2.0);
    for (const WarehouseZone &zone : map.zones) {
        ZoneLayout layout;
        layout.zone = &zone;
        layout.cellWidth = cellWidth;
        layout.cellHeight = cellHeight;
        layout.title = QRectF(left, y, size.width() - left - right, titleHeight);
        y += titleHeight + columnLabelHeight;
        layout.grid = QRectF(left, y, zone.columns * cellWidth, zone.rows * cellHeight);
        layouts.append(layout);
        y += zone.rows * cellHeight + gap;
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
            const QRectF label(layout.grid.left() + column * layout.cellWidth,
                               layout.grid.top() - 18, layout.cellWidth, 16);
            painter.drawText(label, Qt::AlignCenter, QString::number(column + 1));
        }
        for (int row = 0; row < layout.zone->rows; ++row) {
            const QRectF label(layout.grid.left() - 40,
                               layout.grid.top() + row * layout.cellHeight,
                               30, layout.cellHeight);
            painter.drawText(label, Qt::AlignRight | Qt::AlignVCenter,
                             QString::number(row + 1));
        }

        for (const WarehouseCell &cell : layout.zone->cells) {
            if (cell.row <= 0 || cell.column <= 0)
                continue;
            const QRectF tile(layout.grid.left() + (cell.column - 1) * layout.cellWidth + 2,
                              layout.grid.top() + (cell.row - 1) * layout.cellHeight + 2,
                              layout.cellWidth - 4, layout.cellHeight - 4);

            const bool filled = cell.total > 0;
            QColor heat = Theme::instance().color(Theme::Role::MapBorder);
            if (filled) {
                if (cell.fillPercent <= 50)
                    heat = Theme::instance().color(Theme::Role::Success);
                else if (cell.fillPercent <= 85)
                    heat = Theme::instance().color(Theme::Role::Warning);
                else
                    heat = Theme::instance().color(Theme::Role::Danger);
            }

            QColor fill = filled ? heat : Theme::instance().color(Theme::Role::MapEmpty);
            if (filled) {
                fill.setAlpha(Theme::instance().isDark() ? 55 : 35);
            }
            const QColor border = filled ? heat : Theme::instance().color(Theme::Role::MapBorder);

            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(tile, 8, 8);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(border, 1.0));
            painter.drawRoundedRect(tile, 8, 8);

            if (filled) {
                const QRectF track(tile.left() + 5, tile.bottom() - 7,
                                   qMax<qreal>(2, tile.width() - 10), 3.0);
                painter.setPen(Qt::NoPen);
                painter.setBrush(Theme::instance().color(Theme::Role::Border));
                painter.drawRoundedRect(track, 1.5, 1.5);
                QRectF bar = track;
                bar.setWidth(track.width() * qBound(0, cell.fillPercent, 100) / 100.0);
                painter.setBrush(heat);
                painter.drawRoundedRect(bar, 1.5, 1.5);
            }

            const bool showAddress = layout.cellWidth >= 50;
            if (showAddress) {
                QFont addressFont = Theme::monoFont();
                addressFont.setPointSizeF(qBound(6.5, layout.cellWidth / 5.6, 8.0));
                painter.setFont(addressFont);
                painter.setPen(Theme::instance().color(
                    filled ? Theme::Role::MapText : Theme::Role::Muted));
                const QFontMetrics addressMetrics(addressFont);
                const QString addressText = addressMetrics.elidedText(
                    cell.address, Qt::ElideMiddle, qMax(10, int(tile.width()) - 6));
                painter.drawText(tile.adjusted(3, 4, -3, -4),
                                 Qt::AlignHCenter | Qt::AlignTop, addressText);
            }

            if (filled) {
                QFont totalFont = Theme::monoFont();
                totalFont.setPointSizeF(qBound(8.0, layout.cellWidth / 5.0, 10.5));
                totalFont.setBold(true);
                painter.setFont(totalFont);
                painter.setPen(Theme::instance().color(Theme::Role::MapText));
                painter.drawText(
                    showAddress ? tile.adjusted(3, 0, -3, -12) : tile.adjusted(3, 0, -3, -8),
                    Qt::AlignHCenter | Qt::AlignVCenter,
                    QString::number(cell.total));
            }

            if (cell.address == m_selectedAddress) {
                painter.setBrush(Qt::NoBrush);
                painter.setPen(QPen(Theme::instance().color(Theme::Role::Text), 2.2));
                painter.drawRoundedRect(tile.adjusted(1, 1, -1, -1), 7, 7);
            } else if (cell.address == m_hoveredAddress) {
                const QColor accent = Theme::instance().color(Theme::Role::Accent);
                QColor overlay = accent;
                overlay.setAlpha(30);
                painter.setBrush(overlay);
                painter.setPen(Qt::NoPen);
                painter.drawRoundedRect(tile, 8, 8);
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
        if (!address.isEmpty() && m_model) {
            const WarehouseCell cell = m_model->map().cellByAddress(address);
            const QString text = cell.total > 0
                ? tr("%1\nЗанято %2 из %3 (%4%)\nПозиций: %5")
                      .arg(cell.address)
                      .arg(cell.total)
                      .arg(cell.capacity)
                      .arg(cell.fillPercent)
                      .arg(cell.rows.size())
                : tr("%1\nСвободно · ёмкость %2").arg(cell.address).arg(cell.capacity);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            QToolTip::showText(event->globalPosition().toPoint(), text, this);
#else
            QToolTip::showText(event->globalPos(), text, this);
#endif
        } else {
            QToolTip::hideText();
        }
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void WarehouseMapWidget::leaveEvent(QEvent *event)
{
    m_hoveredAddress.clear();
    setCursor(Qt::ArrowCursor);
    QToolTip::hideText();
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
        const int column = int((position.x() - layout.grid.left()) / layout.cellWidth) + 1;
        const int row = int((position.y() - layout.grid.top()) / layout.cellHeight) + 1;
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
    legend->setSpacing(16);
    m_legendFree = new QLabel(tr("● Свободно"));
    m_legendLow = new QLabel(tr("● до 50%"));
    m_legendMid = new QLabel(tr("● 50–85%"));
    m_legendHigh = new QLabel(tr("● 85%+"));
    legend->addWidget(m_legendFree);
    legend->addWidget(m_legendLow);
    legend->addWidget(m_legendMid);
    legend->addWidget(m_legendHigh);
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
    auto *capacityCaption = new QLabel(tr("Ёмкость"));
    capacityCaption->setObjectName(QStringLiteral("Muted"));
    m_capacity = new QLabel(tr("—"));
    auto *fillCaption = new QLabel(tr("Заполнено"));
    fillCaption->setObjectName(QStringLiteral("Muted"));
    m_fill = new QLabel(tr("—"));
    detailsGrid->addWidget(totalCaption, 0, 0);
    detailsGrid->addWidget(m_total, 0, 1, Qt::AlignRight);
    detailsGrid->addWidget(positionsCaption, 1, 0);
    detailsGrid->addWidget(m_positions, 1, 1, Qt::AlignRight);
    detailsGrid->addWidget(capacityCaption, 2, 0);
    detailsGrid->addWidget(m_capacity, 2, 1, Qt::AlignRight);
    detailsGrid->addWidget(fillCaption, 3, 0);
    detailsGrid->addWidget(m_fill, 3, 1, Qt::AlignRight);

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
    m_capacity->setText(tr("—"));
    m_fill->setText(tr("—"));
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
    QString meta = tr("Зона %1 · место %2").arg(m_cell.zone).arg(m_cell.column);
    if (m_cell.aisle > 0)
        meta += tr(" · проход %1").arg(m_cell.aisle);
    if (!m_cell.kind.isEmpty())
        meta += QStringLiteral("\n") + warehouseKindLabel(m_cell.kind);
    m_cellMeta->setText(meta);
    m_total->setText(QString::number(m_cell.total));
    m_positions->setText(QString::number(m_cell.rows.size()));
    m_capacity->setText(QString::number(m_cell.capacity));
    m_fill->setText(QStringLiteral("%1%").arg(m_cell.fillPercent));

    m_products->clear();
    if (m_cell.rows.isEmpty()) {
        m_hint->setText(tr("Ячейка пуста — можно разместить товар."));
    } else {
        for (const CellStock &row : m_cell.rows) {
            const QString amount = row.unit.isEmpty()
                ? QString::number(row.quantity)
                : QStringLiteral("%1 %2").arg(row.quantity).arg(row.unit);
            auto *item = new QListWidgetItem(
                tr("%1 — %2").arg(row.name, amount), m_products);
            QString tooltip = QStringLiteral("%1 · %2").arg(row.sku, row.barcode);
            if (!row.lot.isEmpty())
                tooltip += QStringLiteral("\nПартия: %1").arg(row.lot);
            item->setToolTip(tooltip);
        }
        m_hint->setText(tr("Заполнено %1% от ёмкости. Можно отобрать позицию.")
                            .arg(m_cell.fillPercent));
    }

    m_place->setEnabled(true);
    m_pick->setEnabled(m_cell.total > 0);
}

void MapPage::updateLegendStyles()
{
    const QColor free = Theme::instance().color(Theme::Role::Gray);
    const QColor low = Theme::instance().color(Theme::Role::Success);
    const QColor mid = Theme::instance().color(Theme::Role::Warning);
    const QColor high = Theme::instance().color(Theme::Role::Danger);
    m_legendFree->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(free.name()));
    m_legendLow->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(low.name()));
    m_legendMid->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(mid.name()));
    m_legendHigh->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(high.name()));
}
