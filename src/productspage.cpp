#include "productspage.h"
#include "types.h"
#include "ui_productspage.h"

#include <QAbstractItemModel>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QTableView>
#include <QTimer>

ProductsPage::ProductsPage(QWidget *parent)
    : QWidget(parent)
{
    Ui::ProductsPage ui;
    ui.setupUi(this);
    setMinimumWidth(1);
    m_contentLayout = ui.contentLayout;
    m_refresh = ui.refreshButton;
    m_productCount = ui.productCount;
    m_search = ui.ProductSearch;
    m_products = ui.ProductsTable;
    m_stockSubtitle = ui.stockSubtitle;
    m_stockSummary = ui.stockSummary;
    m_stock = ui.StockTable;
    m_place = ui.placeButton;
    m_move = ui.moveButton;
    m_pick = ui.pickButton;

    m_products->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_stock->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(350);

    connect(m_search, &QLineEdit::textChanged, m_debounce, qOverload<>(&QTimer::start));
    connect(m_debounce, &QTimer::timeout, this, [this] {
        emit searchChanged(m_search->text().trimmed());
    });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        m_debounce->stop();
        emit searchChanged(m_search->text().trimmed());
    });
    connect(m_refresh, &QPushButton::clicked, this, &ProductsPage::refreshRequested);
    connect(m_place, &QPushButton::clicked, this, &ProductsPage::placeRequested);
    connect(m_move, &QPushButton::clicked, this, &ProductsPage::moveRequested);
    connect(m_pick, &QPushButton::clicked, this, &ProductsPage::pickRequested);
    connect(m_stock, &QTableView::doubleClicked, this, [this] {
        if (m_pick->isEnabled())
            emit pickRequested();
    });
}

void ProductsPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_contentLayout->setDirection(width() < 800 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
}

void ProductsPage::setProductsModel(QAbstractItemModel *model)
{
    m_products->setModel(model);
    if (!model)
        return;
    if (model->columnCount() > 1)
        m_products->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    connect(m_products->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this](const QModelIndex &current, const QModelIndex &) {
                const QString sku = current.isValid()
                    ? current.data(ModelRoles::IdRole).toString() : QString();
                m_hasProduct = !sku.isEmpty();
                updateActions();
                emit productSelectionChanged(sku);
            });
}

void ProductsPage::setStockModel(QAbstractItemModel *model)
{
    m_stock->setModel(model);
    if (!model)
        return;
    if (model->columnCount() > 0)
        m_stock->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    connect(m_stock->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this](const QModelIndex &current, const QModelIndex &) {
                updateActions();
                emit stockSelectionChanged(current.isValid()
                                               ? current.data(ModelRoles::IdRole).toString()
                                               : QString());
            });
}

void ProductsPage::setProductCount(int count)
{
    m_productCount->setText(tr("Найдено: %1").arg(count));
}

void ProductsPage::setProductInfo(const QString &name, const QString &sku,
                                  const QString &barcode, const QString &unit,
                                  const QString &category)
{
    m_hasProduct = !sku.isEmpty();
    if (!m_hasProduct) {
        m_stockSubtitle->setText(tr("Выберите товар"));
        m_stockSubtitle->setToolTip({});
        m_stockSummary->setText(tr("Всего: —   Адресов: —"));
        updateActions();
        return;
    }
    QString text = QStringLiteral("%1 · %2").arg(sku, name);
    if (!category.isEmpty())
        text += QStringLiteral(" · %1").arg(category);
    if (!unit.isEmpty())
        text += QStringLiteral(" · %1").arg(unit);
    m_stockSubtitle->setText(text);

    QStringList tooltip;
    if (!barcode.isEmpty())
        tooltip.append(tr("Штрихкод: %1").arg(barcode));
    if (!category.isEmpty())
        tooltip.append(tr("Категория: %1").arg(category));
    if (!unit.isEmpty())
        tooltip.append(tr("Единица: %1").arg(unit));
    m_stockSubtitle->setToolTip(tooltip.join(QLatin1Char('\n')));
    updateActions();
}

void ProductsPage::setStockSummary(int total, int addresses, const QString &unit)
{
    const QString amount = unit.isEmpty()
        ? QString::number(total)
        : QStringLiteral("%1 %2").arg(total).arg(unit);
    m_stockSummary->setText(tr("Всего: %1   Адресов: %2").arg(amount).arg(addresses));
}

void ProductsPage::setBusy(bool busy)
{
    m_refresh->setEnabled(!busy);
    m_search->setEnabled(!busy);
}

bool ProductsPage::selectFirstProduct()
{
    if (!m_products->model() || m_products->model()->rowCount() == 0)
        return false;
    const QModelIndex index = m_products->model()->index(0, 0);
    m_products->setCurrentIndex(index);
    m_products->selectRow(0);
    return true;
}

bool ProductsPage::selectProductBySku(const QString &sku)
{
    if (!m_products->model() || sku.isEmpty())
        return false;
    for (int row = 0; row < m_products->model()->rowCount(); ++row) {
        const QModelIndex index = m_products->model()->index(row, 0);
        if (index.data(ModelRoles::IdRole).toString() == sku) {
            m_products->setCurrentIndex(index);
            m_products->selectRow(row);
            return true;
        }
    }
    return false;
}

bool ProductsPage::selectStockAddress(const QString &address)
{
    if (!m_stock->model() || address.isEmpty())
        return false;
    for (int row = 0; row < m_stock->model()->rowCount(); ++row) {
        const QModelIndex index = m_stock->model()->index(row, 0);
        if (index.data(ModelRoles::IdRole).toString().compare(address, Qt::CaseInsensitive) == 0) {
            m_stock->setCurrentIndex(index);
            m_stock->selectRow(row);
            return true;
        }
    }
    return false;
}

void ProductsPage::clearStockSelection()
{
    m_stock->clearSelection();
    m_stock->setCurrentIndex(QModelIndex());
}

void ProductsPage::setSearchQuery(const QString &query)
{
    m_debounce->stop();
    m_search->setText(query);
    m_debounce->stop();
    emit searchChanged(query.trimmed());
}

QString ProductsPage::selectedProductSku() const
{
    const QModelIndex index = m_products->currentIndex();
    return index.isValid() ? index.data(ModelRoles::IdRole).toString() : QString();
}

QString ProductsPage::selectedStockAddress() const
{
    const QModelIndex index = m_stock->currentIndex();
    return index.isValid() ? index.data(ModelRoles::IdRole).toString() : QString();
}

QString ProductsPage::searchQuery() const
{
    return m_search->text().trimmed();
}

void ProductsPage::updateActions()
{
    const bool hasStockAddress = m_hasProduct && !selectedStockAddress().isEmpty();
    m_place->setEnabled(m_hasProduct);
    m_move->setEnabled(hasStockAddress);
    m_pick->setEnabled(hasStockAddress);
}
