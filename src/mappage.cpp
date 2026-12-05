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
#include <QPolygonF>
#include <QPushButton>
#include <QStringList>
#include <QToolTip>
#include <QVBoxLayout>

namespace {

struct ViewTransform {
    qreal scale = 1.0;
    QPointF offset;

    QPointF map(const QPointF &point) const { return point * scale + offset; }

    QRectF map(const QRectF &rect) const
    {
        return QRectF(map(rect.topLeft()), map(rect.bottomRight())).normalized();
    }

    QPolygonF map(const QPolygonF &polygon) const
    {
        QPolygonF result;
        result.reserve(polygon.size());
        for (const QPointF &point : polygon)
            result.append(map(point));
        return result;
    }
};

ViewTransform fitLayout(const QRectF &bounds, const QRect &widgetRect, qreal padding)
{
    ViewTransform transform;
    if (bounds.width() <= 0 || bounds.height() <= 0)
        return transform;

    const QRectF available = QRectF(widgetRect).adjusted(padding, padding, -padding, -padding);
    if (available.width() <= 0 || available.height() <= 0)
        return transform;

    transform.scale = qMin(available.width() / bounds.width(),
                           available.height() / bounds.height());
    const QPointF logicalCenter = bounds.center();
    const QPointF screenCenter = available.center();
    transform.offset = screenCenter - logicalCenter * transform.scale;
    return transform;
}

QColor withAlpha(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return color;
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
    if (m_model) {
        connect(m_model, &WarehouseMapModel::mapChanged, this, [this] {
            rebuildLayout();
        });
    }
    rebuildLayout();
}

void WarehouseMapWidget::rebuildLayout()
{
    m_layout = WarehouseLayoutEngine::build(m_model ? m_model->map() : WarehouseMap());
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
    QToolTip::hideText();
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

    if (!m_layout.isValid()) {
        painter.setPen(Theme::instance().color(Theme::Role::Muted));
        painter.drawText(rect(), Qt::AlignCenter, tr("Состояние склада не загружено"));
        return;
    }

    const ViewTransform view = fitLayout(m_layout.bounds, rect(), 14);
    const QColor card = Theme::instance().color(Theme::Role::Card);
    const QColor floor = Theme::instance().color(Theme::Role::CardAlt);
    const QColor border = Theme::instance().color(Theme::Role::Border);
    const QColor muted = Theme::instance().color(Theme::Role::Muted);
    const QColor text = Theme::instance().color(Theme::Role::Text);

    painter.setPen(QPen(Theme::instance().color(Theme::Role::Gray), 3.0));
    painter.setBrush(floor);
    painter.drawPolygon(view.map(m_layout.room));

    painter.setPen(QPen(border, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolygon(view.map(m_layout.room));

    painter.setPen(Qt::NoPen);
    painter.setBrush(Theme::instance().isDark()
                         ? Theme::instance().color(Theme::Role::Border)
                         : card);
    for (const QRectF &aisle : m_layout.aisles)
        painter.drawRect(view.map(aisle));

    for (const LayoutBank &bank : m_layout.banks) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(muted, Theme::instance().isDark() ? 90 : 70));
        painter.drawRect(view.map(bank.spine));

        for (const LayoutRack &rack : bank.racks) {
            const QRectF tile = view.map(rack.rect);
            const bool filled = rack.totalUnits > 0;
            QColor heat = Theme::instance().color(Theme::Role::MapBorder);
            if (filled) {
                if (rack.fillPercent <= 50)
                    heat = Theme::instance().color(Theme::Role::Success);
                else if (rack.fillPercent <= 85)
                    heat = Theme::instance().color(Theme::Role::Warning);
                else
                    heat = Theme::instance().color(Theme::Role::Danger);
            }

            QColor fill = filled ? heat : Theme::instance().color(Theme::Role::MapEmpty);
            if (filled)
                fill.setAlpha(Theme::instance().isDark() ? 55 : 35);
            QColor cellBorder = Theme::instance().color(Theme::Role::MapBorder);
            if (filled)
                cellBorder = heat;
            else if (Theme::instance().isDark())
                cellBorder = withAlpha(muted, 110);

            const qreal radius = qMin<qreal>(6.0, qMin(tile.width(), tile.height()) / 4.0);
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(tile, radius, radius);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(cellBorder, 1.0));
            painter.drawRoundedRect(tile, radius, radius);

            if (filled && tile.width() > 12 && tile.height() > 10) {
                QFont valueFont = Theme::monoFont();
                valueFont.setPixelSize(qBound(7, int(tile.height() * 0.42), 11));
                valueFont.setBold(true);
                painter.setFont(valueFont);
                painter.setPen(Theme::instance().color(Theme::Role::MapText));
                painter.drawText(tile.adjusted(2, 0, -2, -4), Qt::AlignCenter,
                                 QString::number(rack.totalUnits));
            }

            const bool selected = !m_selectedAddress.isEmpty()
                && rack.addresses.contains(m_selectedAddress, Qt::CaseInsensitive);
            if (selected) {
                painter.setBrush(Qt::NoBrush);
                painter.setPen(QPen(text, 2.2));
                painter.drawRoundedRect(tile.adjusted(1, 1, -1, -1),
                                        qMax<qreal>(1.0, radius - 1.0),
                                        qMax<qreal>(1.0, radius - 1.0));
            } else if (!m_hoveredAddress.isEmpty()
                       && rack.addresses.contains(m_hoveredAddress, Qt::CaseInsensitive)) {
                painter.setBrush(withAlpha(Theme::instance().color(Theme::Role::Accent), 30));
                painter.setPen(Qt::NoPen);
                painter.drawRoundedRect(tile, radius, radius);
            }
        }
    }

    QFont labelFont = font();
    labelFont.setPixelSize(10);
    labelFont.setBold(true);
    painter.setFont(labelFont);
    painter.setPen(muted);
    for (const LayoutLabel &label : m_layout.labels) {
        const QPointF anchor = view.map(label.anchor);
        QString textLabel = tr("ЗОНА %1").arg(label.zone);
        if (!label.aisle.isEmpty() && label.aisle != QStringLiteral("—"))
            textLabel += tr("  ·  ПРОХОД %1").arg(label.aisle);
        const QRectF labelRect(anchor.x() - 160, anchor.y() - 18, 320, 18);
        painter.drawText(labelRect, Qt::AlignHCenter | Qt::AlignBottom, textLabel);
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

    const ViewTransform view = fitLayout(m_layout.bounds, rect(), 14);
    const QPointF logical = (position - view.offset) / view.scale;
    const LayoutRack *rack = m_layout.rackAtPoint(logical);
    const QString address = rack ? rack->primary.address : QString();

    if (address != m_hoveredAddress) {
        m_hoveredAddress = address;
        setCursor(address.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
        if (rack) {
            QString text = tr("%1\nЗона %2")
                               .arg(rack->primary.address, rack->zone);
            if (rack->aisle != QStringLiteral("—"))
                text += tr(" · проход %1").arg(rack->aisle);
            text += tr("\nЗанято %1 из %2 ед. (%3%)")
                        .arg(rack->totalUnits)
                        .arg(rack->capacity)
                        .arg(rack->fillPercent);
            if (rack->cells.size() > 1) {
                QStringList ids;
                for (const WarehouseCell &cell : rack->cells) {
                    if (ids.size() == 4) {
                        ids.append(QStringLiteral("…"));
                        break;
                    }
                    ids.append(cell.address);
                }
                text += tr("\nЯчейки: %1").arg(ids.join(QStringLiteral(", ")));
            }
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
    if (!m_layout.isValid())
        return {};
    const ViewTransform view = fitLayout(m_layout.bounds, rect(), 14);
    if (view.scale <= 0)
        return {};
    const QPointF logical = (position - view.offset) / view.scale;
    const LayoutRack *rack = m_layout.rackAtPoint(logical);
    return rack ? rack->primary.address : QString();
}

MapPage::MapPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(Theme::ContentInset, 22, Theme::ContentInset, 24);
    root->setSpacing(16);

    auto *header = new QHBoxLayout;
    auto *heading = new QVBoxLayout;
    auto *title = new QLabel(tr("Карта склада"));
    title->setObjectName(QStringLiteral("PageTitle"));
    auto *subtitle = new QLabel(tr("Условная схема стеллажных блоков и проходов. Нажмите на ячейку или наведите курсор для подсказки."));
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
    auto *mapTitle = new QLabel(tr("План склада"));
    mapTitle->setObjectName(QStringLiteral("SectionTitle"));
    m_mapSummary = new QLabel(tr("Ячеек: —"));
    m_mapSummary->setObjectName(QStringLiteral("Muted"));
    mapHeader->addWidget(mapTitle);
    mapHeader->addStretch();
    mapHeader->addWidget(m_mapSummary);

    m_map = new WarehouseMapWidget;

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
    m_move = new QPushButton(tr("Переместить"));
    m_move->setProperty("variant", QStringLiteral("secondary"));
    m_move->setToolTip(tr("Переместить товар из выбранной ячейки"));
    m_pick = new QPushButton(tr("Отобрать отсюда"));
    m_place->setEnabled(false);
    m_move->setEnabled(false);
    m_pick->setEnabled(false);

    detailsLayout->addWidget(detailsTitle);
    detailsLayout->addWidget(m_cellCode);
    detailsLayout->addWidget(m_cellMeta);
    detailsLayout->addLayout(detailsGrid);
    detailsLayout->addWidget(productsTitle);
    detailsLayout->addWidget(m_products, 1);
    detailsLayout->addWidget(m_hint);
    detailsLayout->addWidget(m_place);
    detailsLayout->addWidget(m_move);
    detailsLayout->addWidget(m_pick);

    content->addWidget(mapCard, 1);
    content->addWidget(detailsCard);
    root->addLayout(content, 1);

    connect(m_refresh, &QPushButton::clicked, this, &MapPage::refreshRequested);
    connect(m_place, &QPushButton::clicked, this, &MapPage::placeRequested);
    connect(m_move, &QPushButton::clicked, this, &MapPage::moveRequested);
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
    m_move->setEnabled(false);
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
    m_move->setEnabled(m_cell.total > 0);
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
