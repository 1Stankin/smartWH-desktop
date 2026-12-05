#include "dialogs.h"
#include "appconfig.h"
#include "domain.h"
#include "theme.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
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
    if (product.total > 0) {
        text += product.unit.isEmpty()
            ? QObject::tr(" · всего %1").arg(product.total)
            : QObject::tr(" · всего %1 %2").arg(product.total).arg(product.unit);
    }
    return text;
}

}

TaskDialog::TaskDialog(const QList<Product> &products,
                       const QHash<QString, int> &availableAtSource,
                       const QHash<QString, int> &freeCapacityAtTarget,
                       const TaskDraft &preset, QWidget *parent)
    : QDialog(parent)
    , m_products(products)
    , m_availableAtSource(availableAtSource)
    , m_freeCapacityAtTarget(freeCapacityAtTarget)
{
    setWindowTitle(tr("Новое задание"));
    setMinimumWidth(560);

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
    if (!m_availableAtSource.isEmpty())
        m_type->addItem(taskTypeLabel(TaskType::Pick), taskTypeKey(TaskType::Pick));

    m_product = new QComboBox;

    m_quantity = new QSpinBox;
    m_quantity->setRange(1, 100000);
    m_quantity->setValue(1);

    m_from = new QLineEdit;
    m_from->setObjectName(QStringLiteral("CodeInput"));
    m_from->setPlaceholderText(tr("Например, A-1-1"));
    m_to = new QLineEdit;
    m_to->setObjectName(QStringLiteral("CodeInput"));
    m_to->setPlaceholderText(tr("Например, A-1-2"));

    form->addRow(tr("Операция"), m_type);
    form->addRow(tr("Товар"), m_product);
    form->addRow(tr("Количество"), m_quantity);
    form->addRow(tr("Откуда"), m_from);
    form->addRow(tr("Куда"), m_to);
    root->addLayout(form);

    m_availability = new QLabel;
    m_availability->setObjectName(QStringLiteral("Muted"));
    m_availability->setWordWrap(true);
    m_capacityHint = new QLabel;
    m_capacityHint->setObjectName(QStringLiteral("Muted"));
    m_capacityHint->setWordWrap(true);
    m_capacityHint->setVisible(false);
    root->addWidget(m_availability);
    root->addWidget(m_capacityHint);

    auto *buttons = makeButtons(this, tr("Создать"));
    m_ok = buttons->button(QDialogButtonBox::Ok);
    root->addWidget(buttons);

    int typeIndex = m_type->findData(taskTypeKey(preset.type));
    if (typeIndex < 0)
        typeIndex = m_type->findData(taskTypeKey(TaskType::Place));
    m_type->setCurrentIndex(qMax(0, typeIndex));
    m_from->setText(preset.fromAddress);
    m_to->setText(preset.toAddress);
    updateAddressFields();
    updateProductList();

    if (!preset.sku.isEmpty()) {
        const int productIndex = m_product->findData(preset.sku);
        if (productIndex >= 0)
            m_product->setCurrentIndex(productIndex);
    }
    updateAvailability();
    m_quantity->setValue(qBound(1, qMax(1, preset.quantity), m_quantity->maximum()));
    updateTargetCapacity();

    connect(m_type, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        updateAddressFields();
        updateProductList();
        updateTargetCapacity();
    });
    connect(m_product, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        updateAvailability();
    });
    connect(m_to, &QLineEdit::textChanged, this, [this] {
        updateTargetCapacity();
    });
    connect(m_quantity, qOverload<int>(&QSpinBox::valueChanged), this, [this] {
        updateTargetCapacity();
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
        result.fromAddress = normalizeAddress(m_from->text());
    if (taskTypeHasTarget(result.type))
        result.toAddress = normalizeAddress(m_to->text());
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
    if (taskTypeHasTarget(result.type) && !m_freeCapacityAtTarget.isEmpty()) {
        const auto it = m_freeCapacityAtTarget.constFind(result.toAddress);
        if (it != m_freeCapacityAtTarget.constEnd()
            && result.quantity > qMax(0, it.value())) {
            const int free = qMax(0, it.value());
            QMessageBox::warning(
                this, tr("Новое задание"),
                free == 0 ? tr("Ячейка %1 заполнена.").arg(result.toAddress)
                          : tr("В ячейке %1 свободно только %2 ед.")
                                .arg(result.toAddress)
                                .arg(free));
            return;
        }
    }
    if (taskTypeHasSource(result.type) && !m_availableAtSource.isEmpty()) {
        const int available = m_availableAtSource.value(result.sku, 0);
        if (available <= 0) {
            QMessageBox::warning(this, tr("Новое задание"),
                                 tr("В выбранной ячейке нет этого товара."));
            return;
        }
        if (result.quantity > available) {
            QMessageBox::warning(this, tr("Новое задание"),
                                 tr("На адресе доступно только %1.").arg(available));
            return;
        }
    }
    QDialog::accept();
}

void TaskDialog::updateAddressFields()
{
    const TaskType type = taskTypeFromKey(m_type->currentData().toString());
    const bool source = taskTypeHasSource(type);
    const bool target = taskTypeHasTarget(type);

    const bool sourceLimited = taskTypeHasSource(type) && !m_availableAtSource.isEmpty();
    m_from->setEnabled(source);
    m_to->setEnabled(target);
    m_from->setReadOnly(sourceLimited);
    m_from->setToolTip(sourceLimited
                           ? tr("Адрес источника задан выбранной ячейкой")
                           : QString());
    m_to->setToolTip({});

    if (sourceLimited) {
        m_from->setPlaceholderText(tr("Адрес источника задан выбранной ячейкой"));
        m_to->setPlaceholderText(type == TaskType::Pick
                                     ? tr("Не используется")
                                     : tr("Куда, например A-1-2"));
    } else if (type == TaskType::Place) {
        m_from->setPlaceholderText(tr("Не используется"));
        m_to->setPlaceholderText(tr("Куда разместить, например A-1-1"));
    } else {
        m_from->setPlaceholderText(tr("Откуда, например A-1-1"));
        m_to->setPlaceholderText(tr("Куда, например A-1-2"));
    }
}

void TaskDialog::updateProductList()
{
    const TaskType type = taskTypeFromKey(m_type->currentData().toString());
    const QString previous = m_product->currentData().toString();

    const bool sourceLimited = taskTypeHasSource(type) && !m_availableAtSource.isEmpty();
    const QSignalBlocker blocker(m_product);
    m_product->clear();
    for (const Product &product : m_products) {
        if (sourceLimited && m_availableAtSource.value(product.sku, 0) <= 0)
            continue;
        m_product->addItem(productLabel(product), product.sku);
    }

    if (m_product->count() == 0) {
        m_product->addItem(tr("Нет доступных товаров"), QString());
    } else {
        const int previousIndex = m_product->findData(previous);
        m_product->setCurrentIndex(previousIndex >= 0 ? previousIndex : 0);
    }
    updateAvailability();
}

void TaskDialog::updateAvailability()
{
    const TaskType type = taskTypeFromKey(m_type->currentData().toString());
    const QString sku = m_product->currentData().toString();

    const bool sourceLimited = taskTypeHasSource(type) && !m_availableAtSource.isEmpty();
    if (!sourceLimited) {
        m_availability->setVisible(false);
        m_quantity->setMaximum(100000);
        updateOkState();
        return;
    }

    const int available = m_availableAtSource.value(sku, 0);
    QString unit;
    for (const Product &product : m_products) {
        if (product.sku == sku) {
            unit = product.unit;
            break;
        }
    }
    const QString amount = unit.isEmpty()
        ? QString::number(available)
        : QStringLiteral("%1 %2").arg(available).arg(unit);

    m_availability->setVisible(true);
    if (available > 0) {
        m_availability->setText(tr("Доступно на адресе: %1").arg(amount));
        m_quantity->setMaximum(qMin(available, 100000));
        if (m_quantity->value() > m_quantity->maximum())
            m_quantity->setValue(m_quantity->maximum());
    } else {
        m_availability->setText(tr("В выбранной ячейке нет этого товара."));
        m_quantity->setMaximum(1);
    }
    updateOkState();
}

void TaskDialog::updateTargetCapacity()
{
    const TaskType type = taskTypeFromKey(m_type->currentData().toString());
    if (!taskTypeHasTarget(type) || m_freeCapacityAtTarget.isEmpty()) {
        m_capacityHint->clear();
        m_capacityHint->setVisible(false);
        m_capacityHint->setStyleSheet({});
        updateOkState();
        return;
    }

    const QString address = normalizeAddress(m_to->text());
    if (address.isEmpty()) {
        m_capacityHint->clear();
        m_capacityHint->setVisible(false);
        m_capacityHint->setStyleSheet({});
        updateOkState();
        return;
    }

    const auto it = m_freeCapacityAtTarget.constFind(address);
    if (it == m_freeCapacityAtTarget.constEnd()) {
        m_capacityHint->clear();
        m_capacityHint->setVisible(false);
        m_capacityHint->setStyleSheet({});
        updateOkState();
        return;
    }

    const int free = qMax(0, it.value());
    const int quantity = m_quantity->value();
    const bool fits = quantity <= free;
    m_capacityHint->setVisible(true);
    if (fits) {
        m_capacityHint->setText(
            tr("Свободно в ячейке %1: %2 ед.").arg(address).arg(free));
        m_capacityHint->setStyleSheet({});
    } else {
        m_capacityHint->setText(free == 0
            ? tr("Ячейка %1 заполнена.").arg(address)
            : tr("В ячейке %1 свободно только %2 ед.").arg(address).arg(free));
        m_capacityHint->setStyleSheet(
            QStringLiteral("color: %1;")
                .arg(Theme::instance().color(Theme::Role::Danger).name()));
    }
    updateOkState();
}

void TaskDialog::updateOkState()
{
    const TaskType type = taskTypeFromKey(m_type->currentData().toString());
    const QString sku = m_product->currentData().toString();
    bool ok = !sku.isEmpty();

    if (taskTypeHasSource(type) && !m_availableAtSource.isEmpty()) {
        const int available = m_availableAtSource.value(sku, 0);
        if (m_quantity->value() > available)
            ok = false;
    }

    if (taskTypeHasTarget(type) && !m_freeCapacityAtTarget.isEmpty()) {
        const QString address = normalizeAddress(m_to->text());
        const auto it = m_freeCapacityAtTarget.constFind(address);
        if (it != m_freeCapacityAtTarget.constEnd()
            && m_quantity->value() > qMax(0, it.value())) {
            ok = false;
        }
    }

    m_ok->setEnabled(ok);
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
    const QString amount = task.unit.isEmpty()
        ? QString::number(task.quantity)
        : QStringLiteral("%1 %2").arg(task.quantity).arg(task.unit);
    addRow(tr("Количество"), amount);
    root->addWidget(summary);

    auto *form = new QFormLayout;
    form->setHorizontalSpacing(18);
    form->setVerticalSpacing(10);

    if (task.type == TaskType::Pick) {
        m_scannedCode = new QLineEdit(task.barcode);
        m_scannedCode->setObjectName(QStringLiteral("CodeInput"));
        m_scannedCode->setPlaceholderText(tr("Отсканируйте или введите штрихкод"));
        form->addRow(tr("Штрихкод"), m_scannedCode);
    }

    m_actualQuantity = new QSpinBox;
    m_actualQuantity->setRange(1, 100000);
    m_actualQuantity->setValue(qMax(1, task.quantity));
    if (!task.unit.isEmpty())
        m_actualQuantity->setSuffix(QStringLiteral(" %1").arg(task.unit));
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
