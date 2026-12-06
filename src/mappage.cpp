#include "mappage.h"
#include <QSignalBlocker>
#include "domain.h"
#include "models.h"
#include "theme.h"
#include "ui_mappage.h"

#include <QApplication>
#include <QFontMetricsF>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QPushButton>
#include <QResizeEvent>
#include <QStringList>
#include <QToolTip>
#include <QTransform>

#include <cmath>

namespace {

constexpr qreal mapPadding = 14.0;
constexpr qreal minZoom = 1.0;
constexpr qreal maxZoom = 8.0;
constexpr qreal zoomStep = 1.25;
constexpr qreal addressZoom = 2.5;
constexpr qreal labelEmInMapUnits = 0.14;

QPointF mousePosition(const QMouseEvent &event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event.position();
#else
    return event.localPos();
#endif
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
    const QRectF previousBounds = m_layout.bounds;
    m_layout = WarehouseLayoutEngine::build(m_model ? m_model->map() : WarehouseMap());
    if (!m_layout.isValid() || previousBounds != m_layout.bounds)
        resetView();
    else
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

bool WarehouseMapWidget::focusAddress(const QString &address)
{
    if (!m_model)
        return false;

    WarehouseCell cell = m_model->cellByAddress(address.trimmed());
    if (!cell.isValid())
        cell = m_model->cellByAddress(normalizeAddress(address));
    if (!cell.isValid())
        return false;

    for (const LayoutBank &bank : m_layout.banks) {
        for (const LayoutRack &rack : bank.racks) {
            if (!rack.addresses.contains(cell.address))
                continue;
            m_zoom = qMax(m_zoom, addressZoom);
            setViewCenter(rack.rect.center());
            setSelectedAddress(cell.address);
            emit cellClicked(cell.address);
            return true;
        }
    }
    return false;
}

void WarehouseMapWidget::zoomIn()
{
    zoomAt(m_zoom * zoomStep, QRectF(rect()).center());
}

void WarehouseMapWidget::zoomOut()
{
    zoomAt(m_zoom / zoomStep, QRectF(rect()).center());
}

void WarehouseMapWidget::resetView()
{
    m_mousePressed = false;
    m_dragging = false;
    m_zoom = minZoom;
    setViewCenter(m_layout.bounds.center());
}

qreal WarehouseMapWidget::fitScale() const
{
    const QRectF bounds = m_layout.bounds;
    const QRectF available = QRectF(rect()).adjusted(
        mapPadding, mapPadding, -mapPadding, -mapPadding);
    if (bounds.isEmpty() || available.isEmpty())
        return 1.0;
    return qMin(available.width() / bounds.width(), available.height() / bounds.height());
}

QTransform WarehouseMapWidget::viewTransform() const
{
    const qreal scale = fitScale() * m_zoom;
    const QPointF offset = QRectF(rect()).center() - m_viewCenter * scale;
    return QTransform(scale, 0.0, 0.0, scale, offset.x(), offset.y());
}

void WarehouseMapWidget::zoomAt(qreal zoom, const QPointF &anchor)
{
    if (!m_layout.isValid())
        return;
    const qreal boundedZoom = qBound(minZoom, zoom, maxZoom);
    if (boundedZoom == m_zoom)
        return;
    if (boundedZoom == minZoom) {
        resetView();
        return;
    }
    const QPointF logicalAnchor = viewTransform().inverted().map(anchor);
    m_zoom = boundedZoom;
    setViewCenter(logicalAnchor - (anchor - QRectF(rect()).center()) / (fitScale() * m_zoom));
}

void WarehouseMapWidget::setViewCenter(const QPointF &center)
{
    const QRectF bounds = m_layout.bounds;
    m_viewCenter = QPointF(qBound(bounds.left(), center.x(), bounds.right()),
                           qBound(bounds.top(), center.y(), bounds.bottom()));
    m_hoveredAddress.clear();
    QToolTip::hideText();
    if (!m_dragging)
        unsetCursor();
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

    const QTransform view = viewTransform();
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
        painter.drawRect(view.mapRect(aisle));

    for (const LayoutBank &bank : m_layout.banks) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(muted, Theme::instance().isDark() ? 90 : 70));
        painter.drawRect(view.mapRect(bank.spine));

        for (const LayoutRack &rack : bank.racks) {
            const QRectF tile = view.mapRect(rack.rect);
            if (!tile.intersects(QRectF(rect())))
                continue;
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
                const QString quantity = QString::number(rack.totalUnits);
                QFont valueFont = Theme::monoFont();
                valueFont.setBold(true);
                valueFont.setPixelSize(qMax(7, int(tile.height() * 0.42)));
                const qreal textWidth = QFontMetricsF(valueFont, this).horizontalAdvance(quantity);
                const qreal availableWidth = tile.width() - 4.0;
                if (textWidth > availableWidth)
                    valueFont.setPixelSize(qMax(1, int(valueFont.pixelSize() * availableWidth / textWidth)));
                painter.setFont(valueFont);
                painter.setPen(Theme::instance().color(Theme::Role::MapText));
                painter.drawText(tile, Qt::AlignCenter, quantity);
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
    labelFont.setPixelSize(qMax(1, qRound(labelEmInMapUnits * view.m11())));
    labelFont.setBold(true);
    painter.setFont(labelFont);
    const QFontMetricsF metrics(labelFont, this);
    painter.setPen(muted);
    for (const LayoutLabel &label : m_layout.labels) {
        const QPointF anchor = view.map(label.anchor);
        QString textLabel = tr("ЗОНА %1").arg(label.zone);
        if (!label.aisle.isEmpty() && label.aisle != QStringLiteral("—"))
            textLabel += tr("  ·  ПРОХОД %1").arg(label.aisle);
        const qreal textWidth = metrics.horizontalAdvance(textLabel);
        const qreal availableWidth = qMax(1.0, qMin(label.maxWidth * view.m11(),
                                                    width() - 2 * mapPadding));
        painter.save();
        painter.translate(anchor.x(), anchor.y() - metrics.descent());
        if (textWidth > availableWidth) {
            const qreal scale = availableWidth / textWidth;
            painter.scale(scale, scale);
        }
        painter.drawText(QPointF(-textWidth / 2, 0), textLabel);
        painter.restore();
    }
}

void WarehouseMapWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_layout.isValid()) {
        QWidget::mousePressEvent(event);
        return;
    }

    m_mousePressed = true;
    m_pressPosition = mousePosition(*event);
    m_dragOrigin = m_viewCenter;
    event->accept();
}

void WarehouseMapWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_mousePressed) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    m_mousePressed = false;
    if (m_dragging) {
        m_dragging = false;
        unsetCursor();
    } else {
        const QString address = addressForRack(rackAtPosition(mousePosition(*event)));
        if (!address.isEmpty()) {
            setSelectedAddress(address);
            emit cellClicked(address);
        }
    }
    event->accept();
}

void WarehouseMapWidget::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF position = mousePosition(*event);
    if (m_mousePressed) {
        const QPointF delta = position - m_pressPosition;
        if (!m_dragging && delta.manhattanLength() >= QApplication::startDragDistance()) {
            m_dragging = true;
            if (m_zoom > minZoom)
                setCursor(Qt::ClosedHandCursor);
        }
        if (m_dragging) {
            if (m_zoom > minZoom)
                setViewCenter(m_dragOrigin - delta / (fitScale() * m_zoom));
            event->accept();
            return;
        }
    }

    const LayoutRack *rack = rackAtPosition(position);
    const QString address = addressForRack(rack);

    if (address != m_hoveredAddress) {
        m_hoveredAddress = address;
        setCursor(address.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
        if (rack) {
            QString text = tr("%1\nЗона %2")
                               .arg(address, rack->zone);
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

void WarehouseMapWidget::wheelEvent(QWheelEvent *event)
{
    const int delta = event->angleDelta().y();
    if (delta == 0 || !m_layout.isValid()) {
        QWidget::wheelEvent(event);
        return;
    }
    zoomAt(m_zoom * std::pow(zoomStep, delta / 120.0), event->position());
    event->accept();
}

void WarehouseMapWidget::leaveEvent(QEvent *event)
{
    m_hoveredAddress.clear();
    if (!m_dragging)
        unsetCursor();
    QToolTip::hideText();
    update();
    QWidget::leaveEvent(event);
}

const LayoutRack *WarehouseMapWidget::rackAtPosition(const QPointF &position) const
{
    if (!m_layout.isValid())
        return nullptr;
    return m_layout.rackAtPoint(viewTransform().inverted().map(position));
}

QString WarehouseMapWidget::addressForRack(const LayoutRack *rack) const
{
    if (!rack)
        return {};
    if (rack->addresses.contains(m_selectedAddress, Qt::CaseInsensitive))
        return m_selectedAddress;
    return rack->primary.address;
}

MapPage::MapPage(QWidget *parent)
    : QWidget(parent)
    , m_ui(std::make_unique<Ui::MapPage>())
{
    m_ui->setupUi(this);

    connect(m_ui->placeButton, &QPushButton::clicked, this, &MapPage::placeRequested);
    connect(m_ui->moveButton, &QPushButton::clicked, this, &MapPage::moveRequested);
    connect(m_ui->pickButton, &QPushButton::clicked, this, &MapPage::pickRequested);
    connect(m_ui->addressSearch, &QLineEdit::returnPressed, this, &MapPage::findAddress);
    connect(m_ui->findAddressButton, &QPushButton::clicked, this, &MapPage::findAddress);
    m_ui->productLocations->hide();
    connect(m_ui->addressSearch, &QLineEdit::textChanged, this, [this] {
        m_productQuery.clear();
        m_ui->productLocations->clear();
        m_ui->productLocations->hide();
        m_ui->addressResult->hide();
    });
    connect(m_ui->productLocations, qOverload<int>(&QComboBox::activated), this, &MapPage::selectLocation);
    connect(m_ui->CellProducts, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        m_selectedSku = item ? item->data(Qt::UserRole).toString() : QString();
        updateActions();
    });
    connect(m_ui->zoomInButton, &QPushButton::clicked,
            m_ui->warehouseMap, &WarehouseMapWidget::zoomIn);
    connect(m_ui->zoomOutButton, &QPushButton::clicked,
            m_ui->warehouseMap, &WarehouseMapWidget::zoomOut);
    connect(m_ui->resetViewButton, &QPushButton::clicked,
            m_ui->warehouseMap, &WarehouseMapWidget::resetView);
    connect(m_ui->warehouseMap, &WarehouseMapWidget::cellClicked, this,
            [this](const QString &address) {
                m_ui->addressResult->hide();
                m_selectedSku.clear();
                emit cellSelected(address);
                if (m_cell.rows.size() == 1) {
                    m_selectedSku = m_cell.rows.first().sku;
                    updateDetails();
                }
            });
    connect(&Theme::instance(), &Theme::changed, this, &MapPage::updateLegendStyles);

    m_ui->addressResult->hide();
    updateLegendStyles();
}

MapPage::~MapPage() = default;

void MapPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    constexpr int detailWidth = 320;
    constexpr int preferredMapWidth = 480;
    const auto *pageLayout = m_ui->MapPageLayout;
    const QMargins margins = pageLayout->contentsMargins();
    const int mapWidth = qMax(preferredMapWidth, m_ui->mapCard->minimumSizeHint().width());
    const int requiredWidth = margins.left() + margins.right() + mapWidth
        + m_ui->mapContentLayout->spacing() + detailWidth;
    const bool stacked = event->size().width() <= requiredWidth;
    const auto direction = stacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    if (m_ui->mapContentLayout->direction() == direction)
        return;
    m_ui->cellDetailsCard->setMinimumWidth(stacked ? 0 : detailWidth);
    m_ui->cellDetailsCard->setMaximumWidth(stacked ? QWIDGETSIZE_MAX : detailWidth);
    m_ui->mapContentLayout->setDirection(direction);
}

void MapPage::setMapModel(WarehouseMapModel *model)
{
    if (m_model)
        disconnect(m_model, nullptr, this, nullptr);
    m_model = model;
    m_ui->warehouseMap->setModel(model);
    if (model)
        connect(model, &WarehouseMapModel::mapChanged, this, &MapPage::updateProductLocations);
}

void MapPage::setCatalog(const QList<Product> &products)
{
    m_catalog.clear();
    for (const Product &product : products)
        m_catalog.insert(product.sku, product);
    updateProductLocations();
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
    m_ui->addressSearch->clear();
    m_selectedSku.clear();
    m_ui->warehouseMap->clearSelection();
    m_ui->CellCode->setText(tr("—"));
    m_ui->cellMetadata->setText(tr("Выберите ячейку на карте или найдите её по адресу"));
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
    m_ui->warehouseMap->setEnabled(!busy);
    m_ui->addressSearch->setEnabled(!busy);
    m_ui->findAddressButton->setEnabled(!busy);
    m_ui->zoomInButton->setEnabled(!busy);
    m_ui->zoomOutButton->setEnabled(!busy);
    m_ui->resetViewButton->setEnabled(!busy);
}

void MapPage::findAddress()
{
    const QString address = m_ui->addressSearch->text().trimmed();
    if (m_ui->warehouseMap->focusAddress(address)) {
        m_ui->addressResult->hide();
        return;
    }

    if (address.isEmpty()) {
        m_ui->addressResult->setText(tr("Введите адрес ячейки или название товара."));
        m_ui->addressResult->show();
        return;
    }
    m_productQuery = address;
    updateProductLocations();
    if (m_ui->productLocations->count())
        selectLocation(qMax(0, m_ui->productLocations->currentIndex()));
    else if (m_cell.isValid()) {
        m_selectedSku.clear();
        updateDetails();
    }
}

void MapPage::selectLocation(int index)
{
    auto *locations = m_ui->productLocations;
    if (!m_ui->warehouseMap->focusAddress(locations->itemData(index).toString()))
        return;
    locations->setCurrentIndex(index);
    m_selectedSku = locations->itemData(index, Qt::UserRole + 1).toString();
    updateDetails();
}

void MapPage::updateProductLocations()
{
    if (!m_model || m_productQuery.isEmpty())
        return;

    auto *locations = m_ui->productLocations;
    const auto map = m_model->map();
    QStringList labels, addresses, skus;
    for (const WarehouseZone &zone : map.zones) {
        for (const WarehouseCell &cell : zone.cells) {
            for (const CellStock &stock : cell.rows) {
                const Product product = m_catalog.value(stock.sku);
                const QString name = stock.name.isEmpty() ? product.name : stock.name;
                if (stock.quantity <= 0 || !(name.contains(m_productQuery, Qt::CaseInsensitive)
                    || product.sourceName.contains(m_productQuery, Qt::CaseInsensitive)
                    || stock.sku.contains(m_productQuery, Qt::CaseInsensitive)
                    || stock.barcode.contains(m_productQuery, Qt::CaseInsensitive)
                    || product.barcode.contains(m_productQuery, Qt::CaseInsensitive)))
                    continue;
                labels.append(tr("%1 · %2 · %3 · %4 %5").arg(cell.address, stock.sku, name)
                              .arg(stock.quantity).arg(stock.unit));
                addresses.append(cell.address);
                skus.append(stock.sku);
            }
        }
    }

    bool changed = labels.size() != locations->count();
    for (int i = 0; !changed && i < labels.size(); ++i)
        changed = locations->itemText(i) != labels.at(i);
    if (changed) {
        const QString selected = locations->currentData().toString();
        const QString sku = locations->currentData(Qt::UserRole + 1).toString();
        locations->clear();
        int restored = -1;
        for (int i = 0; i < labels.size(); ++i) {
            locations->addItem(labels.at(i), addresses.at(i));
            locations->setItemData(i, skus.at(i), Qt::UserRole + 1);
            if (addresses.at(i) == selected && skus.at(i) == sku)
                restored = i;
        }
        locations->setCurrentIndex(restored);
    }
    locations->setVisible(!labels.isEmpty());
    m_ui->addressResult->setVisible(labels.isEmpty());
    if (labels.isEmpty())
        m_ui->addressResult->setText(tr("Адрес или товар с остатком не найден."));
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

    const QSignalBlocker blocker(m_ui->CellProducts);
    m_ui->CellProducts->clear();
    if (m_cell.rows.isEmpty()) {
        m_ui->cellHint->setText(tr("Ячейка пуста — можно разместить товар."));
    } else {
        for (const CellStock &row : m_cell.rows) {
            const QString amount = row.unit.isEmpty()
                ? QString::number(row.quantity)
                : QStringLiteral("%1 %2").arg(row.quantity).arg(row.unit);
            auto *item = new QListWidgetItem(
                tr("%1 · %2 — %3").arg(row.sku, row.name, amount), m_ui->CellProducts);
            item->setData(Qt::UserRole, row.sku);
            if (m_selectedSku == row.sku)
                m_ui->CellProducts->setCurrentItem(item);
            QString tooltip = QStringLiteral("%1 · %2").arg(row.sku, row.barcode);
            if (!row.lot.isEmpty())
                tooltip += QStringLiteral("\nПартия: %1").arg(row.lot);
            item->setToolTip(tooltip);
        }
    }
    if (!m_ui->CellProducts->currentItem())
        m_selectedSku.clear();
    m_ui->placeButton->setEnabled(true);
    updateActions();
}

void MapPage::updateActions()
{
    if (m_cell.total > 0)
        m_ui->cellHint->setText(m_selectedSku.isEmpty()
            ? tr("Выберите товар в содержимом ячейки.")
            : tr("Выбран товар %1.").arg(m_selectedSku));
    m_ui->moveButton->setEnabled(!m_selectedSku.isEmpty());
    m_ui->pickButton->setEnabled(!m_selectedSku.isEmpty());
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
