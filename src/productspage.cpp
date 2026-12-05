#include "productspage.h"
#include "theme.h"
#include "types.h"

#include <QAbstractItemModel>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QFrame *makeCard(QVBoxLayout **layout)
{
    auto *card = new QFrame;
    card->setObjectName(QStringLiteral("Card"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 18, 18, 18);
    cardLayout->setSpacing(12);
    *layout = cardLayout;
    return card;
}

QLabel *makeSectionTitle(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("SectionTitle"));
    return label;
}

}

ProductsPage::ProductsPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(Theme::ContentInset, 22, Theme::ContentInset, 24);
    root->setSpacing(16);

    auto *header = new QHBoxLayout;
    auto *heading = new QVBoxLayout;
    auto *title = new QLabel(tr("Товары и остатки"));
    title->setObjectName(QStringLiteral("PageTitle"));
    auto *subtitle = new QLabel(tr("Найдите товар, проверьте остатки по адресам и оформите операцию."));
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

    QVBoxLayout *productsLayout = nullptr;
    QFrame *productsCard = makeCard(&productsLayout);
    auto *productsHeader = new QHBoxLayout;
    productsHeader->addWidget(makeSectionTitle(tr("Каталог товаров")));
    productsHeader->addStretch();
    m_productCount = new QLabel(tr("Найдено: 0"));
    m_productCount->setObjectName(QStringLiteral("Muted"));
    productsHeader->addWidget(m_productCount);

    m_search = new QLineEdit;
    m_search->setObjectName(QStringLiteral("ProductSearch"));
    m_search->setPlaceholderText(tr("Поиск по названию или SKU"));
    m_search->setClearButtonEnabled(true);

    m_products = new QTableView;
    m_products->setObjectName(QStringLiteral("ProductsTable"));
    m_products->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_products->setSelectionMode(QAbstractItemView::SingleSelection);
    m_products->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_products->setAlternatingRowColors(true);
    m_products->setSortingEnabled(false);
    m_products->verticalHeader()->hide();
    m_products->horizontalHeader()->setHighlightSections(false);
    m_products->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_products->setMinimumWidth(460);

    productsLayout->addLayout(productsHeader);
    productsLayout->addWidget(m_search);
    productsLayout->addWidget(m_products, 1);

    QVBoxLayout *stockLayout = nullptr;
    QFrame *stockCard = makeCard(&stockLayout);
    auto *stockHeader = new QHBoxLayout;
    stockHeader->addWidget(makeSectionTitle(tr("Остатки по адресам")));
    stockHeader->addStretch();

    m_stockSubtitle = new QLabel(tr("Выберите товар"));
    m_stockSubtitle->setObjectName(QStringLiteral("Muted"));
    m_stockSubtitle->setWordWrap(true);

    m_stock = new QTableView;
    m_stock->setObjectName(QStringLiteral("StockTable"));
    m_stock->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_stock->setSelectionMode(QAbstractItemView::SingleSelection);
    m_stock->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_stock->setAlternatingRowColors(true);
    m_stock->setSortingEnabled(false);
    m_stock->verticalHeader()->hide();
    m_stock->horizontalHeader()->setHighlightSections(false);
    m_stock->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

    m_stockSummary = new QLabel(tr("Всего: —   Адресов: —"));
    m_stockSummary->setObjectName(QStringLiteral("Muted"));

    auto *stockFooter = new QHBoxLayout;
    stockFooter->addStretch();
    m_place = new QPushButton(tr("Разместить"));
    m_place->setProperty("variant", QStringLiteral("secondary"));
    m_move = new QPushButton(tr("Переместить"));
    m_move->setProperty("variant", QStringLiteral("secondary"));
    m_move->setToolTip(tr("Переместить товар из выбранной ячейки"));
    m_pick = new QPushButton(tr("Отобрать"));
    m_place->setEnabled(false);
    m_move->setEnabled(false);
    m_pick->setEnabled(false);

    stockFooter->addWidget(m_place);
    stockFooter->addWidget(m_move);
    stockFooter->addWidget(m_pick);

    stockLayout->addLayout(stockHeader);
    stockLayout->addWidget(m_stockSubtitle);
    stockLayout->addWidget(m_stockSummary);
    stockLayout->addWidget(m_stock, 1);
    stockLayout->addLayout(stockFooter);

    content->addWidget(productsCard, 3);
    content->addWidget(stockCard, 2);
    root->addLayout(content, 1);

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
