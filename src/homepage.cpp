#include "homepage.h"
#include "models.h"
#include "theme.h"
#include "ui_homepage.h"

#include <QDate>
#include <QHeaderView>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QStyle>

MetricButton::MetricButton(QWidget *parent)
    : QPushButton(parent)
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAutoDefault(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

QSize MetricButton::sizeHint() const
{
    return layout() ? layout()->sizeHint() : QPushButton::sizeHint();
}

QSize MetricButton::minimumSizeHint() const
{
    return layout() ? layout()->minimumSize() : QPushButton::minimumSizeHint();
}

WarehouseFillChart::WarehouseFillChart(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setStyleSheet(QStringLiteral("background: transparent;"));
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void WarehouseFillChart::setData(int units, int capacity)
{
    m_units = qMax(0, units);
    m_capacity = qMax(0, capacity);
    update();
}

QSize WarehouseFillChart::sizeHint() const
{
    return QSize(220, 220);
}

void WarehouseFillChart::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF area = QRectF(rect()).adjusted(20, 8, -20, -8);
    const qreal side = qMin(area.width(), area.height());
    if (side <= 0)
        return;
    QRectF circle(0, 0, side, side);
    circle.moveCenter(area.center());

    const qreal ratio = m_capacity > 0
        ? qBound<qreal>(0.0, qreal(m_units) / qreal(m_capacity), 1.0) : 0.0;
    QPen track(Theme::instance().color(Theme::Role::Border), 16.0,
               Qt::SolidLine, Qt::RoundCap);
    painter.setPen(track);
    painter.drawArc(circle.adjusted(10, 10, -10, -10), 0, 360 * 16);

    if (ratio > 0.0) {
        QPen fill(Theme::instance().color(Theme::Role::Accent), 16.0,
                  Qt::SolidLine, Qt::RoundCap);
        painter.setPen(fill);
        painter.drawArc(circle.adjusted(10, 10, -10, -10), 90 * 16,
                        -qRound(ratio * 360 * 16));
    }

    QFont valueFont = Theme::monoFont();
    valueFont.setPointSizeF(24.0);
    valueFont.setBold(true);
    painter.setFont(valueFont);
    painter.setPen(Theme::instance().color(Theme::Role::Text));
    painter.drawText(circle.adjusted(0, -10, 0, -10), Qt::AlignCenter,
                     QStringLiteral("%1%").arg(qRound(ratio * 100)));

    QFont captionFont = font();
    captionFont.setPointSizeF(9.0);
    painter.setFont(captionFont);
    painter.setPen(Theme::instance().color(Theme::Role::Muted));
    painter.drawText(circle.adjusted(0, 34, 0, 34), Qt::AlignCenter, tr("занято"));
}

HomePage::HomePage(LogTableModel *log, QWidget *parent)
    : QWidget(parent)
    , m_ui(std::make_unique<Ui::HomePage>())
{
    m_ui->setupUi(this);
    setMinimumWidth(1); // Allow the scroll area's viewport to trigger reflow.
    setAttribute(Qt::WA_OpaquePaintEvent);

    const QString date = QLocale(QLocale::Russian)
                             .toString(QDate::currentDate(), QStringLiteral("d MMMM, dddd"));
    m_ui->dateLabel->setText(m_ui->dateLabel->text().arg(date));

    setSortableTableModel(m_ui->RecentTable, log, 0, Qt::DescendingOrder);
    auto *header = m_ui->RecentTable->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(2, QHeaderView::Stretch);
    const auto updateEmptyState = [this, log] {
        const bool empty = log->rowCount() == 0;
        m_ui->RecentTable->setVisible(!empty);
        m_ui->recentEmptyLabel->setVisible(empty);
    };
    connect(log, &QAbstractItemModel::modelReset, this, updateEmptyState);
    updateEmptyState();

    for (auto *card : {m_ui->productsMetricCard, m_ui->cellsMetricCard,
                       m_ui->tasksMetricCard, m_ui->operationsMetricCard}) {
        for (auto *label : card->findChildren<QLabel *>())
            label->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    connect(m_ui->productsMetricCard, &QPushButton::clicked, this, &HomePage::productsRequested);
    connect(m_ui->cellsMetricCard, &QPushButton::clicked, this, &HomePage::mapRequested);
    connect(m_ui->tasksMetricCard, &QPushButton::clicked, this, &HomePage::tasksRequested);
    connect(m_ui->operationsMetricCard, &QPushButton::clicked, this, &HomePage::journalRequested);
    connect(m_ui->viewJournalButton, &QPushButton::clicked, this, &HomePage::journalRequested);
    connect(&Theme::instance(), &Theme::changed, this, &HomePage::updateIcons);

    updateIcons();
    setConnectionState(ConnectionStatus::Checking);
    setMetrics(0, 0, 0, 0, 0, 0, 0);
}

HomePage::~HomePage() = default;

void HomePage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    const bool narrow = width() < 810;
    const int columns = narrow ? 2 : 4;
    auto *grid = m_ui->metricsLayout;
    if (narrow != (grid->itemAtPosition(1, 0) != nullptr)) {
        const QList<QWidget *> cards{m_ui->productsMetricCard, m_ui->cellsMetricCard,
                                     m_ui->tasksMetricCard, m_ui->operationsMetricCard};
        for (int i = 0; i < cards.size(); ++i) {
            grid->setColumnStretch(i, i < columns ? 1 : 0);
            grid->removeWidget(cards[i]);
            grid->addWidget(cards[i], i / columns, i % columns);
        }
    }
    const bool stack = width() < 960;
    const auto direction = stack ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    if (m_ui->homeContentLayout->direction() == direction)
        return;
    m_ui->homeContentLayout->setDirection(direction);
    m_ui->chartCard->setMaximumWidth(stack ? QWIDGETSIZE_MAX : 300);
}

void HomePage::setMetrics(int products, int cells, int occupied, int newTasks,
                          int operations, int units, int capacity)
{
    m_ui->productsValue->setText(QString::number(products));
    m_ui->cellsValue->setText(QStringLiteral("%1 / %2").arg(occupied).arg(cells));
    m_ui->tasksValue->setText(QString::number(newTasks));
    m_ui->operationsValue->setText(QString::number(operations));
    const auto describe = [](QPushButton *card, const QLabel *caption, const QLabel *value) {
        card->setAccessibleDescription(caption->text() + QStringLiteral(": ") + value->text());
    };
    describe(m_ui->productsMetricCard, m_ui->productsCaption, m_ui->productsValue);
    describe(m_ui->cellsMetricCard, m_ui->cellsCaption, m_ui->cellsValue);
    describe(m_ui->tasksMetricCard, m_ui->tasksCaption, m_ui->tasksValue);
    describe(m_ui->operationsMetricCard, m_ui->operationsCaption, m_ui->operationsValue);
    m_ui->fillChart->setData(units, capacity);
    m_ui->fillCaption->setText(tr("Занято %1 из %2 единиц").arg(units).arg(capacity));
}

void HomePage::setServerAddress(const QString &address)
{
    m_serverAddress = address;
    updateConnectionToolTip();
}

void HomePage::updateConnectionToolTip()
{
    const QString hint = m_ui->StatusBanner->accessibleDescription();
    m_ui->StatusBanner->setToolTip(m_serverAddress.isEmpty() ? hint : hint + QLatin1Char('\n') + m_serverAddress);
}

void HomePage::setConnectionState(ConnectionStatus status)
{
    const QString state = connectionStatusProperty(status);
    auto *badge = m_ui->StatusBanner;
    if (badge->property("state").toString() == state)
        return;

    const QString title = connectionStatusText(status);
    m_ui->StatusTitle->setText(title);
    badge->setAccessibleName(title);
    QString hint;
    switch (status) {
    case ConnectionStatus::Checking: hint = tr("Ожидаем ответ сервера склада"); break;
    case ConnectionStatus::Online: hint = tr("Для загрузки свежих данных нажмите «Обновить»"); break;
    case ConnectionStatus::Offline: hint = tr("Проверьте адрес сервера в настройках. Связь проверяется автоматически."); break;
    }
    badge->setAccessibleDescription(hint);
    updateConnectionToolTip();
    badge->setProperty("state", state);
    QWidget *const parts[] = {badge, m_ui->StatusDot, m_ui->StatusTitle};
    for (auto *part : parts) {
        part->style()->unpolish(part);
        part->style()->polish(part);
        part->update();
    }
}

void HomePage::updateIcons()
{
    m_tile = QPixmap(); // Rebuild the tinted background for the new theme.
    const QColor ink = Theme::instance().color(Theme::Role::Accent);
    const QList<QLabel *> icons = {m_ui->productsIcon, m_ui->cellsIcon,
                                  m_ui->tasksIcon, m_ui->operationsIcon};
    for (int i = 0; i < icons.size(); ++i)
        icons.at(i)->setPixmap(Theme::lineIcon(i + 1, ink).pixmap(22, 22));
    update();
}

// BG_Tile has constant red and blue channels. Its green channel records the
// antialiased 1C motif, from 204 (paper) to 174 (solid mark).
static QPixmap lightHomePattern(const QImage &source, const QColor &accent)
{
    QImage pattern = source.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < pattern.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(pattern.scanLine(y));
        for (int x = 0; x < pattern.width(); ++x) {
            const int coverage = qBound(0, 204 - qGreen(row[x]), 30);
            row[x] = qRgba(accent.red(), accent.green(), accent.blue(), coverage * 3 / 2);
        }
    }
    return QPixmap::fromImage(pattern);
}

void HomePage::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    const qreal scale = devicePixelRatioF();
    if (m_tile.isNull() || !qFuzzyCompare(m_tile.devicePixelRatioF(), scale)) {
        const QImage source(QStringLiteral(":/assets/BG_Tile.png"));
        if (!source.isNull()) {
            // Composite the tile once at screen density; resizing then only copies opaque pixels.
            m_tile = QPixmap(source.size() * scale);
            const Theme &theme = Theme::instance();
            m_tile.fill(theme.isDark() ? theme.color(Theme::Role::Background) : QColor(255, 247, 246));
            {
                QPainter tilePainter(&m_tile);
                if (theme.isDark()) {
                    tilePainter.drawPixmap(m_tile.rect(), QPixmap::fromImage(source));
                    tilePainter.fillRect(m_tile.rect(), QColor(30, 30, 30, 215));
                } else {
                    tilePainter.setRenderHint(QPainter::SmoothPixmapTransform);
                    tilePainter.drawPixmap(m_tile.rect(), lightHomePattern(source, theme.color(Theme::Role::Accent)));
                }
            }
            m_tile.setDevicePixelRatio(scale);
        }
    }

    QPainter painter(this);
    if (m_tile.isNull())
        painter.fillRect(rect(), Theme::instance().color(Theme::Role::Background));
    else
        painter.drawTiledPixmap(rect(), m_tile);
}
