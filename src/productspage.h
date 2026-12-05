#pragma once

#include <QWidget>

class QAbstractItemModel;
class QBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableView;
class QTimer;

class ProductsPage : public QWidget
{
    Q_OBJECT

public:
    explicit ProductsPage(QWidget *parent = nullptr);

    void setProductsModel(QAbstractItemModel *model);
    void setStockModel(QAbstractItemModel *model);
    void setProductCount(int count);
    void setProductInfo(const QString &name, const QString &sku, const QString &barcode,
                        const QString &unit = QString(),
                        const QString &category = QString());
    void setStockSummary(int total, int addresses, const QString &unit = QString());
    void setBusy(bool busy);

    bool selectFirstProduct();
    bool selectProductBySku(const QString &sku);
    bool selectStockAddress(const QString &address);
    void clearStockSelection();
    void setSearchQuery(const QString &query);

    QString selectedProductSku() const;
    QString selectedStockAddress() const;
    QString searchQuery() const;

signals:
    void searchChanged(const QString &query);
    void productSelectionChanged(const QString &sku);
    void stockSelectionChanged(const QString &address);
    void pickRequested();
    void placeRequested();
    void moveRequested();
    void refreshRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateActions();

    QLineEdit *m_search = nullptr;
    QBoxLayout *m_contentLayout = nullptr;
    QTableView *m_products = nullptr;
    QTableView *m_stock = nullptr;
    QLabel *m_productCount = nullptr;
    QLabel *m_stockSubtitle = nullptr;
    QLabel *m_stockSummary = nullptr;
    QPushButton *m_refresh = nullptr;
    QPushButton *m_pick = nullptr;
    QPushButton *m_place = nullptr;
    QPushButton *m_move = nullptr;
    QTimer *m_debounce = nullptr;
    bool m_hasProduct = false;
};
