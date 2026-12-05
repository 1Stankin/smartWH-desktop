#include "dialogs.h"
#include "appconfig.h"
#include "domain.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QDialogButtonBox *makeButtons(QDialog *dialog, const QString &acceptText)
{
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(acceptText);
    QPushButton *cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setText(QObject::tr("Отмена"));
    cancel->setProperty("variant", QStringLiteral("secondary"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

QString productLabel(const Product &product)
{
    QString text = product.sku.isEmpty() ? product.name
                                         : QStringLiteral("%1 · %2").arg(product.sku, product.name);
    if (product.total > 0)
        text += QObject::tr(" · всего %1").arg(product.total);
    return text;
}

}

TaskDialog::TaskDialog(const QList<Product> &products, const TaskDraft &preset, QWidget *parent)
    : QDialog(parent)
    , m_products(products)
{
    setWindowTitle(tr("Новое задание"));
    setMinimumWidth(540);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 20);
    root->setSpacing(14);

    auto *title = new QLabel(tr("Новое складское задание"));
    title->setObjectName(QStringLiteral("PageTitle"));
    auto *subtitle = new QLabel(tr("Операция появится в очереди и будет выполнена после подтверждения."));
    subtitle->setObjectName(QStringLiteral("PageSubtitle"));
    root->addWidget(title);
    root->addWidget(subtitle);

    auto *form = new QFormLayout;
    form->setHorizontalSpacing(18);
    form->setVerticalSpacing(10);

    m_type = new QComboBox;
    m_type->addItem(taskTypeLabel(TaskType::Place), taskTypeKey(TaskType::Place));
    m_type->addItem(taskTypeLabel(TaskType::Move), taskTypeKey(TaskType::Move));
    m_type->addItem(taskTypeLabel(TaskType::Pick), taskTypeKey(TaskType::Pick));

    m_product = new QComboBox;
    if (m_products.isEmpty()) {
        m_product->addItem(tr("Нет доступных товаров"), QString());
    } else {
        for (const Product &product : m_products)
            m_product->addItem(productLabel(product), product.sku);
    }

    m_quantity = new QSpinBox;
    m_quantity->setRange(1, 1000000);
    m_quantity->setValue(1);

    m_from = new QLineEdit;
    m_from->setPlaceholderText(tr("Например, A-1-1"));
    m_to = new QLineEdit;
    m_to->setPlaceholderText(tr("Например, A-1-2"));

    form->addRow(tr("Операция"), m_type);
    form->addRow(tr("Товар"), m_product);
    form->addRow(tr("Количество"), m_quantity);
    form->addRow(tr("Откуда"), m_from);
    form->addRow(tr("Куда"), m_to);
    root->addLayout(form);

    auto *buttons = makeButtons(this, tr("Создать"));
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setEnabled(!m_products.isEmpty());
    root->addWidget(buttons);

    const int typeIndex = m_type->findData(taskTypeKey(preset.type));
    m_type->setCurrentIndex(qMax(0, typeIndex));
    if (!preset.sku.isEmpty()) {
        const int productIndex = m_product->findData(preset.sku);
        if (productIndex >= 0)
            m_product->setCurrentIndex(productIndex);
    }
    m_quantity->setValue(qMax(1, preset.quantity));
    m_from->setText(preset.fromAddress);
    m_to->setText(preset.toAddress);
    updateAddressFields();

    connect(m_type, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        updateAddressFields();
    });
}

TaskDraft TaskDialog::draft() const
{
    TaskDraft result;
    result.type = taskTypeFromKey(m_type->currentData().toString());
    result.sku = m_product->currentData().toString();
    for (const Product &product : m_products) {
        if (product.sku == result.sku) {
            result.productName = product.name;
            break;
        }
    }
    result.quantity = m_quantity->value();
    if (taskTypeHasSource(result.type))
        result.fromAddress = m_from->text().trimmed().toUpper();
    if (taskTypeHasTarget(result.type))
        result.toAddress = m_to->text().trimmed().toUpper();
    return result;
}

void TaskDialog::accept()
{
    const TaskDraft result = draft();
    if (result.sku.isEmpty()) {
        QMessageBox::warning(this, tr("Новое задание"), tr("Выберите товар."));
        return;
    }
    if (taskTypeHasSource(result.type) && result.fromAddress.isEmpty()) {
        QMessageBox::warning(this, tr("Новое задание"), tr("Укажите адрес источника."));
        return;
    }
    if (taskTypeHasTarget(result.type) && result.toAddress.isEmpty()) {
        QMessageBox::warning(this, tr("Новое задание"), tr("Укажите адрес назначения."));
        return;
    }
    if (taskTypeHasSource(result.type) && taskTypeHasTarget(result.type)
        && result.fromAddress == result.toAddress) {
        QMessageBox::warning(this, tr("Новое задание"),
                             tr("Адреса источника и назначения должны различаться."));
        return;
    }
    QDialog::accept();
}

void TaskDialog::updateAddressFields()
{
    const TaskType type = taskTypeFromKey(m_type->currentData().toString());
    const bool source = taskTypeHasSource(type);
    const bool target = taskTypeHasTarget(type);

    m_from->setEnabled(source);
    m_to->setEnabled(target);
    if (!source)
        m_from->clear();
    if (!target)
        m_to->clear();

    if (type == TaskType::Pick) {
        m_from->setPlaceholderText(tr("Откуда отобрать, например A-1-1"));
        m_to->setPlaceholderText(tr("Не используется"));
    } else if (type == TaskType::Place) {
        m_from->setPlaceholderText(tr("Не используется"));
        m_to->setPlaceholderText(tr("Куда разместить, например A-1-1"));
    } else {
        m_from->setPlaceholderText(tr("Откуда, например A-1-1"));
        m_to->setPlaceholderText(tr("Куда, например A-1-2"));
    }
}

ConfirmDialog::ConfirmDialog(const Task &task, QWidget *parent)
    : QDialog(parent)
    , m_task(task)
{
    setWindowTitle(tr("Подтверждение задания"));
    setMinimumWidth(500);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 20);
    root->setSpacing(14);

    auto *title = new QLabel(tr("Подтвердить задание #%1").arg(task.id));
    title->setObjectName(QStringLiteral("PageTitle"));
    auto *subtitle = new QLabel(
        task.typeLabel.isEmpty() ? taskTypeLabel(task.type) : task.typeLabel);
    subtitle->setObjectName(QStringLiteral("PageSubtitle"));
    root->addWidget(title);
    root->addWidget(subtitle);

    auto *summary = new QFrame;
    summary->setObjectName(QStringLiteral("SummaryCard"));
    auto *summaryLayout = new QGridLayout(summary);
    summaryLayout->setContentsMargins(14, 12, 14, 12);
    summaryLayout->setHorizontalSpacing(14);
    summaryLayout->setVerticalSpacing(7);

    int row = 0;
    auto addRow = [&](const QString &caption, const QString &value) {
        auto *captionLabel = new QLabel(caption);
        captionLabel->setObjectName(QStringLiteral("Muted"));
        auto *valueLabel = new QLabel(value);
        valueLabel->setWordWrap(true);
        summaryLayout->addWidget(captionLabel, row, 0);
        summaryLayout->addWidget(valueLabel, row, 1);
        ++row;
    };

    addRow(tr("Товар"), QStringLiteral("%1 · %2").arg(task.sku, task.productName));
    if (!task.fromAddress.isEmpty())
        addRow(tr("Откуда"), task.fromAddress);
    if (!task.toAddress.isEmpty())
        addRow(tr("Куда"), task.toAddress);
    addRow(tr("Количество"), QString::number(task.quantity));
    root->addWidget(summary);

    auto *form = new QFormLayout;
    form->setHorizontalSpacing(18);
    form->setVerticalSpacing(10);

    if (task.type == TaskType::Pick) {
        m_scannedCode = new QLineEdit(task.barcode);
        m_scannedCode->setPlaceholderText(tr("Отсканируйте или введите штрихкод"));
        form->addRow(tr("Штрихкод"), m_scannedCode);
    }

    m_actualQuantity = new QSpinBox;
    m_actualQuantity->setRange(1, 1000000);
    m_actualQuantity->setValue(qMax(1, task.quantity));
    form->addRow(tr("Фактически"), m_actualQuantity);
    root->addLayout(form);

    auto *hint = new QLabel(
        task.type == TaskType::Pick
            ? tr("Для отбора сервер сверит штрихкод с товаром задания.")
            : tr("После подтверждения сервер изменит остатки в одной транзакции."));
    hint->setObjectName(QStringLiteral("Muted"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    root->addWidget(makeButtons(this, tr("Подтвердить")));
}

QString ConfirmDialog::scannedCode() const
{
    return m_scannedCode ? m_scannedCode->text().trimmed() : QString();
}

int ConfirmDialog::actualQuantity() const
{
    return m_actualQuantity->value();
}

void ConfirmDialog::accept()
{
    if (m_task.type == TaskType::Pick && scannedCode().isEmpty()) {
        QMessageBox::warning(this, tr("Подтверждение задания"),
                             tr("Для отбора нужен штрихкод товара."));
        return;
    }
    QDialog::accept();
}

SettingsDialog::SettingsDialog(AppConfig *config, QWidget *parent)
    : QDialog(parent)
    , m_config(config)
{
    setWindowTitle(tr("Настройки"));
    setMinimumWidth(540);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 20);
    root->setSpacing(14);

    auto *title = new QLabel(tr("Подключение к серверу"));
    title->setObjectName(QStringLiteral("PageTitle"));
    auto *subtitle = new QLabel(tr("Адрес FastAPI-сервера WMS без суффикса /api."));
    subtitle->setObjectName(QStringLiteral("PageSubtitle"));
    root->addWidget(title);
    root->addWidget(subtitle);

    auto *form = new QFormLayout;
    form->setHorizontalSpacing(18);
    form->setVerticalSpacing(10);
    m_baseUrl = new QLineEdit(config->baseUrl());
    m_baseUrl->setPlaceholderText(QStringLiteral("http://127.0.0.1:8000"));
    form->addRow(tr("Адрес сервера"), m_baseUrl);
    root->addLayout(form);

    auto *hint = new QLabel(
        tr("Используются GET /state, GET /products, GET /tasks, GET /log и POST /tasks. "
           "Светлая и тёмная тема переключается кнопкой в верхней панели."));
    hint->setObjectName(QStringLiteral("Muted"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    root->addWidget(makeButtons(this, tr("Сохранить")));
}

void SettingsDialog::accept()
{
    const QString baseUrl = m_baseUrl->text().trimmed();
    const QUrl url(baseUrl);
    const QString scheme = url.scheme().toLower();
    if (!url.isValid() || url.host().isEmpty()
        || (scheme != QStringLiteral("http") && scheme != QStringLiteral("https"))) {
        QMessageBox::warning(this, tr("Настройки"),
                             tr("Укажите корректный HTTP(S)-адрес сервера."));
        return;
    }

    m_config->setBaseUrl(baseUrl);
    m_config->save();
    QDialog::accept();
}
