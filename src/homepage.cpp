#include "homepage.h"
#include "domain.h"
#include "theme.h"
#include "ui_homepage.h"

#include <QDate>
#include <QHeaderView>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QStyle>
#include <QTableWidgetItem>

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

HomePage::HomePage(QWidget *parent)
    : QWidget(parent)
    , m_ui(std::make_unique<Ui::HomePage>())
{
    m_ui->setupUi(this);
    setMinimumWidth(1); // Allow the scroll area's viewport to trigger reflow.
    setAttribute(Qt::WA_StyledBackground, true);
    m_tile.load(QStringLiteral(":/assets/BG_Tile.png"));

    const QString date = QLocale(QLocale::Russian)
                             .toString(QDate::currentDate(), QStringLiteral("d MMMM, dddd"));
    m_ui->dateLabel->setText(m_ui->dateLabel->text().arg(date));

    auto *header = m_ui->RecentTable->horizontalHeader();
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(2, QHeaderView::Stretch);

    connect(m_ui->refreshAllButton, &QPushButton::clicked, this, &HomePage::refreshRequested);
    connect(m_ui->importDatasetButton, &QPushButton::clicked, this, &HomePage::importDatasetRequested);
    connect(m_ui->viewJournalButton, &QPushButton::clicked, this, &HomePage::journalRequested);
    connect(&Theme::instance(), &Theme::changed, this, &HomePage::updateIcons);

    updateIcons();
    setMetrics(0, 0, 0, 0, 0, 0, 0);
    setRecentOperations({});
}

HomePage::~HomePage() = default;

void HomePage::setImportBusy(bool busy)
{
    m_ui->importDatasetButton->setEnabled(!busy);
    m_ui->importDatasetButton->setText(busy ? tr("Загрузка…") : tr("Загрузить датасет…"));
}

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
    const bool stack = width() < 700;
    m_ui->homeContentLayout->setDirection(stack ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    m_ui->chartCard->setMaximumWidth(stack ? QWIDGETSIZE_MAX : 300);
}

void HomePage::setMetrics(int products, int cells, int occupied, int newTasks,
                          int operations, int units, int capacity)
{
    m_ui->productsValue->setText(QString::number(products));
    m_ui->cellsValue->setText(QStringLiteral("%1 / %2").arg(occupied).arg(cells));
    m_ui->tasksValue->setText(QString::number(newTasks));
    m_ui->operationsValue->setText(QString::number(operations));
    m_ui->fillChart->setData(units, capacity);
    m_ui->fillCaption->setText(tr("Занято %1 из %2 единиц").arg(units).arg(capacity));
}

void HomePage::setRecentOperations(const QList<LogEntry> &entries)
{
    m_ui->RecentTable->setRowCount(0);
    const int count = qMin(5, entries.size());
    for (int i = 0; i < count; ++i) {
        const LogEntry &entry = entries.at(i);
        m_ui->RecentTable->insertRow(i);
        auto *timeItem = new QTableWidgetItem(
            entry.timestamp.toLocalTime().toString(QStringLiteral("HH:mm")));
        timeItem->setFont(Theme::monoFont());
        auto *typeItem = new QTableWidgetItem(taskTypeLabel(entry.type));
        auto *productItem = new QTableWidgetItem(entry.productName);
        m_ui->RecentTable->setItem(i, 0, timeItem);
        m_ui->RecentTable->setItem(i, 1, typeItem);
        m_ui->RecentTable->setItem(i, 2, productItem);
    }
    m_ui->RecentTable->setVisible(count > 0);
    m_ui->recentEmptyLabel->setVisible(count == 0);
}

void HomePage::setConnectionState(bool online)
{
    const QString state = online ? QStringLiteral("online") : QStringLiteral("offline");
    m_ui->StatusDot->setProperty("state", state);
    m_ui->StatusDot->style()->unpolish(m_ui->StatusDot);
    m_ui->StatusDot->style()->polish(m_ui->StatusDot);
    auto *banner = m_ui->StatusBanner;
    banner->setProperty("state", state);
    banner->style()->unpolish(banner);
    banner->style()->polish(banner);

    m_ui->StatusTitle->setText(online ? tr("Сервер ответил на последний запрос")
                                  : tr("Нет связи с сервером"));
    m_ui->StatusSubtitle->setText(online ? tr("Для загрузки свежих данных нажмите «Обновить»")
                                     : tr("Проверьте адрес сервера и нажмите «Обновить»"));
}

void HomePage::updateIcons()
{
    const QColor ink = Theme::instance().color(Theme::Role::Accent);
    const QList<QLabel *> icons = {m_ui->productsIcon, m_ui->cellsIcon,
                                  m_ui->tasksIcon, m_ui->operationsIcon};
    for (int i = 0; i < icons.size(); ++i)
        icons.at(i)->setPixmap(Theme::lineIcon(i + 1, ink).pixmap(22, 22));
    update();
}

void HomePage::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    if (m_tile.isNull()) {
        painter.fillRect(rect(), Theme::instance().color(Theme::Role::Background));
        return;
    }
    painter.drawTiledPixmap(rect(), m_tile);
    const QColor overlay = Theme::instance().isDark()
        ? QColor(30, 30, 30, 215)
        : QColor(255, 255, 255, 140);
    painter.fillRect(rect(), overlay);
}
