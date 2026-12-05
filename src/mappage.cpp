#include "mappage.h"
#include "domain.h"
#include "models.h"
#include "theme.h"
#include "ui_mappage.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QPushButton>
#include <QStringList>
#include <QToolTip>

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
    setMouseTracking(true);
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
    , m_ui(std::make_unique<Ui::MapPage>())
{
    m_ui->setupUi(this);

    connect(m_ui->refreshButton, &QPushButton::clicked, this, &MapPage::refreshRequested);
    connect(m_ui->placeButton, &QPushButton::clicked, this, &MapPage::placeRequested);
    connect(m_ui->moveButton, &QPushButton::clicked, this, &MapPage::moveRequested);
    connect(m_ui->pickButton, &QPushButton::clicked, this, &MapPage::pickRequested);
    connect(m_ui->warehouseMap, &WarehouseMapWidget::cellClicked, this, &MapPage::cellSelected);
    connect(&Theme::instance(), &Theme::changed, this, &MapPage::updateLegendStyles);

    updateLegendStyles();
}

MapPage::~MapPage() = default;

void MapPage::setMapModel(WarehouseMapModel *model)
{
    m_ui->warehouseMap->setModel(model);
}

void MapPage::setSelectedCell(const WarehouseCell &cell)
{
    m_cell = cell;
    m_ui->warehouseMap->setSelectedAddress(cell.address);
    updateDetails();
}

void MapPage::clearSelection()
{
    m_cell = {};
    m_ui->warehouseMap->clearSelection();
    m_ui->CellCode->setText(tr("—"));
    m_ui->cellMetadata->setText(tr("Нажмите на ячейку карты"));
    m_ui->totalValue->setText(tr("—"));
    m_ui->positionsValue->setText(tr("—"));
    m_ui->capacityValue->setText(tr("—"));
    m_ui->fillValue->setText(tr("—"));
    m_ui->CellProducts->clear();
    m_ui->cellHint->setText(tr("Выберите ячейку на карте."));
    m_ui->placeButton->setEnabled(false);
    m_ui->moveButton->setEnabled(false);
    m_ui->pickButton->setEnabled(false);
}

void MapPage::setSummary(int cells, int occupied)
{
    m_ui->mapSummary->setText(tr("Ячеек: %1 · занято: %2").arg(cells).arg(occupied));
}

void MapPage::setBusy(bool busy)
{
    m_ui->refreshButton->setEnabled(!busy);
    m_ui->warehouseMap->setEnabled(!busy);
}

void MapPage::updateDetails()
{
    if (!m_cell.isValid()) {
        clearSelection();
        return;
    }

    m_ui->CellCode->setText(m_cell.address);
    QString meta = tr("Зона %1 · место %2").arg(m_cell.zone).arg(m_cell.column);
    if (m_cell.aisle > 0)
        meta += tr(" · проход %1").arg(m_cell.aisle);
    if (!m_cell.kind.isEmpty())
        meta += QStringLiteral("\n") + warehouseKindLabel(m_cell.kind);
    m_ui->cellMetadata->setText(meta);
    m_ui->totalValue->setText(QString::number(m_cell.total));
    m_ui->positionsValue->setText(QString::number(m_cell.rows.size()));
    m_ui->capacityValue->setText(QString::number(m_cell.capacity));
    m_ui->fillValue->setText(QStringLiteral("%1%").arg(m_cell.fillPercent));

    m_ui->CellProducts->clear();
    if (m_cell.rows.isEmpty()) {
        m_ui->cellHint->setText(tr("Ячейка пуста — можно разместить товар."));
    } else {
        for (const CellStock &row : m_cell.rows) {
            const QString amount = row.unit.isEmpty()
                ? QString::number(row.quantity)
                : QStringLiteral("%1 %2").arg(row.quantity).arg(row.unit);
            auto *item = new QListWidgetItem(
                tr("%1 — %2").arg(row.name, amount), m_ui->CellProducts);
            QString tooltip = QStringLiteral("%1 · %2").arg(row.sku, row.barcode);
            if (!row.lot.isEmpty())
                tooltip += QStringLiteral("\nПартия: %1").arg(row.lot);
            item->setToolTip(tooltip);
        }
        m_ui->cellHint->setText(tr("Заполнено %1% от ёмкости. Можно отобрать позицию.")
                            .arg(m_cell.fillPercent));
    }

    m_ui->placeButton->setEnabled(true);
    m_ui->moveButton->setEnabled(m_cell.total > 0);
    m_ui->pickButton->setEnabled(m_cell.total > 0);
}

void MapPage::updateLegendStyles()
{
    const QColor free = Theme::instance().color(Theme::Role::Gray);
    const QColor low = Theme::instance().color(Theme::Role::Success);
    const QColor mid = Theme::instance().color(Theme::Role::Warning);
    const QColor high = Theme::instance().color(Theme::Role::Danger);
    m_ui->legendFree->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(free.name()));
    m_ui->legendLow->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(low.name()));
    m_ui->legendMid->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(mid.name()));
    m_ui->legendHigh->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(high.name()));
}
