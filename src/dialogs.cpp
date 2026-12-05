#include "dialogs.h"
#include "apiclient.h"
#include "appconfig.h"
#include "domain.h"
#include "jsoncodec.h"
#include "theme.h"
#include "ui_confirmdialog.h"
#include "ui_settingsdialog.h"
#include "ui_taskdialog.h"

#include <QCheckBox>
#include <QListView>
#include <QMessageBox>
#include <QNetworkReply>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QTimer>
#include <QVBoxLayout>
#include <QUrl>

namespace {

void configureButtons(QDialog *dialog, QDialogButtonBox *buttons, const QString &acceptText)
{
    QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(acceptText);
    QPushButton *cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setText(QObject::tr("Отмена"));
    cancel->setProperty("variant", QStringLiteral("secondary"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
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

void ProductComboBox::showPopup()
{
    auto *picker = new QDialog(this);
    picker->setAttribute(Qt::WA_DeleteOnClose);
    picker->setWindowTitle(tr("Выбор товара"));
    picker->resize(window()->width(), 360);
    auto *layout = new QVBoxLayout(picker);
    auto *search = new QLineEdit(picker);
    search->setPlaceholderText(tr("Поиск по SKU или названию"));
    search->setAccessibleName(search->placeholderText());
    layout->addWidget(search);

    auto *filter = new QSortFilterProxyModel(picker);
    filter->setSourceModel(model());
    filter->setFilterCaseSensitivity(Qt::CaseInsensitive);
    auto *list = new QListView(picker);
    list->setAccessibleName(tr("Товары"));
    list->setModel(filter);
    list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list->setCurrentIndex(filter->index(currentIndex(), 0));
    layout->addWidget(list);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, picker);
    configureButtons(picker, buttons, tr("Выбрать"));
    auto *choose = buttons->button(QDialogButtonBox::Ok);
    auto updateButton = [list, choose] {
        choose->setEnabled(!list->currentIndex().data(Qt::UserRole).toString().isEmpty());
    };
    connect(list->selectionModel(), &QItemSelectionModel::currentChanged, picker, updateButton);
    updateButton();
    layout->addWidget(buttons);
    connect(search, &QLineEdit::textChanged, picker, [list, filter](const QString &text) {
        filter->setFilterFixedString(text.trimmed());
        list->setCurrentIndex(filter->index(0, 0));
    });
    connect(list, &QListView::activated, picker, [picker, choose] {
        if (choose->isEnabled())
            picker->accept();
    });
    connect(picker, &QDialog::accepted, this, [this, list, filter] {
        const QModelIndex choice = filter->mapToSource(list->currentIndex());
        if (choice.isValid()) {
            setCurrentIndex(choice.row());
            emit activated(choice.row());
        }
    });
    connect(picker, &QDialog::finished, this, &QComboBox::hidePopup);
    picker->open();
    search->setFocus();
}

TaskDialog::TaskDialog(const QList<Product> &products,
                       const QHash<QString, int> &availableAtSource,
                       const QHash<QString, int> &freeCapacityAtTarget,
                       const TaskDraft &preset, QWidget *parent, ApiClient *api)
    : QDialog(parent)
    , m_products(products)
    , m_availableAtSource(availableAtSource)
    , m_freeCapacityAtTarget(freeCapacityAtTarget)
    , m_api(api)
{
    Ui::TaskDialog ui;
    ui.setupUi(this);
    m_type = ui.operationType;
    m_product = ui.product;
    m_quantity = ui.quantity;
    m_from = ui.fromAddress;
    m_to = ui.toAddress;
    m_availability = ui.Muted;
    m_capacityHint = ui.capacityHint;
    m_placementSuggestions = ui.placementSuggestions;
    m_suggestionsStatus = ui.suggestionsStatus;
    m_suggestionsStatus->setTextFormat(Qt::PlainText);
    m_suggestions = ui.suggestions;
    m_suggestionsTimer = new QTimer(this);
    m_suggestionsTimer->setSingleShot(true);
    m_suggestionsTimer->setInterval(250);
    configureButtons(this, ui.buttons, tr("Создать"));
    m_ok = ui.buttons->button(QDialogButtonBox::Ok);

    m_type->addItem(taskTypeLabel(TaskType::Place), taskTypeKey(TaskType::Place));
    m_type->addItem(taskTypeLabel(TaskType::Move), taskTypeKey(TaskType::Move));
    if (!m_availableAtSource.isEmpty())
        m_type->addItem(taskTypeLabel(TaskType::Pick), taskTypeKey(TaskType::Pick));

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
        schedulePlacementSuggestions();
    });
    connect(m_product, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        updateAvailability();
        schedulePlacementSuggestions();
    });
    connect(m_to, &QLineEdit::textChanged, this, [this] {
        updateTargetCapacity();
        if (m_suggestions->count() > 0) {
            const int index = m_suggestions->findData(normalizeAddress(m_to->text()));
            m_suggestions->setCurrentIndex(qMax(0, index));
        }
    });
    connect(m_quantity, qOverload<int>(&QSpinBox::valueChanged), this, [this] {
        updateTargetCapacity();
        schedulePlacementSuggestions();
    });
    connect(m_suggestionsTimer, &QTimer::timeout, this, &TaskDialog::loadPlacementSuggestions);
    connect(m_suggestions, qOverload<int>(&QComboBox::activated), this, [this](int index) {
        const QString address = m_suggestions->itemData(index).toString();
        if (!address.isEmpty())
            m_to->setText(address);
    });
    schedulePlacementSuggestions();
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

void TaskDialog::schedulePlacementSuggestions()
{
    ++m_suggestionsRevision;
    m_suggestionsTimer->stop();
    m_suggestions->clear();
    m_suggestions->hide();

    const bool canSuggest = m_api && taskTypeFromKey(m_type->currentData().toString()) == TaskType::Place
        && !m_product->currentData().toString().isEmpty();
    m_placementSuggestions->setVisible(canSuggest);
    if (!canSuggest)
        return;

    m_suggestionsStatus->setText(tr("Ищем подходящие ячейки…"));
    m_suggestionsStatus->show();
    m_suggestionsTimer->start();
}

void TaskDialog::loadPlacementSuggestions()
{
    const quint64 revision = m_suggestionsRevision;
    const quint64 serverGeneration = m_api->serverGeneration();
    const int quantity = m_quantity->value();
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("sku"), m_product->currentData().toString());
    query.addQueryItem(QStringLiteral("qty"), QString::number(quantity));
    QNetworkReply *reply = m_api->get(QStringLiteral("placement/suggest"), query);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, reply, revision, serverGeneration, quantity] {
        if (revision != m_suggestionsRevision || serverGeneration != m_api->serverGeneration())
            return;

        if (!ApiClient::isSuccess(reply)) {
            m_suggestionsStatus->setText(tr("Не удалось загрузить подсказки размещения. "
                                            "Адрес можно ввести вручную."));
            return;
        }

        bool ok = false;
        const QJsonObject payload = JsonCodec::objectFromPayload(reply->readAll(), &ok, nullptr);
        const QJsonValue suggestions = payload.value(QStringLiteral("suggestions"));
        if (!ok || !suggestions.isArray()) {
            m_suggestionsStatus->setText(tr("Сервер вернул некорректные подсказки размещения. "
                                            "Адрес можно ввести вручную."));
            return;
        }

        m_suggestions->addItem(tr("Выбрать подходящую ячейку"));
        for (const QJsonValue &item : suggestions.toArray()) {
            const QJsonObject cell = item.toObject();
            const QString address = normalizeAddress(cell.value(QStringLiteral("address")).toString());
            const int freeCapacity = cell.value(QStringLiteral("free")).toInt();
            if (address.isEmpty() || freeCapacity < quantity)
                continue;
            m_suggestions->addItem(tr("%1 · свободно %2 ед.").arg(address).arg(freeCapacity),
                                   address);
        }

        if (m_suggestions->count() == 1) {
            m_suggestionsStatus->setText(tr("Нет ячеек со свободным местом для этого количества."));
            return;
        }

        const int index = m_suggestions->findData(normalizeAddress(m_to->text()));
        m_suggestions->setCurrentIndex(qMax(0, index));
        m_suggestionsStatus->hide();
        m_suggestions->show();
    });
}

ConfirmDialog::ConfirmDialog(const Task &task, QWidget *parent)
    : QDialog(parent)
    , m_task(task)
{
    Ui::ConfirmDialog ui;
    ui.setupUi(this);
    ui.PageTitle->setText(ui.PageTitle->text().arg(task.id));
    ui.PageSubtitle->setText(task.typeLabel.isEmpty() ? taskTypeLabel(task.type) : task.typeLabel);
    ui.productValue->setText(QStringLiteral("%1 · %2").arg(task.sku, task.productName));
    ui.fromValue->setText(task.fromAddress);
    ui.fromCaption->setVisible(!task.fromAddress.isEmpty());
    ui.fromValue->setVisible(!task.fromAddress.isEmpty());
    ui.toValue->setText(task.toAddress);
    ui.toCaption->setVisible(!task.toAddress.isEmpty());
    ui.toValue->setVisible(!task.toAddress.isEmpty());
    const QString amount = task.unit.isEmpty()
        ? QString::number(task.quantity)
        : QStringLiteral("%1 %2").arg(task.quantity).arg(task.unit);
    ui.quantityValue->setText(amount);

    if (task.type == TaskType::Pick) {
        m_scannedCode = ui.CodeInput;
        ui.Muted->setText(tr("Отсканируйте штрихкод с товара или введите его вручную."));
    } else {
        ui.formLayout->removeRow(ui.CodeInput);
    }

    m_actualQuantity = ui.actualQuantity;
    m_actualQuantity->setMaximum(qMax(1, task.quantity));
    m_actualQuantity->setValue(m_actualQuantity->maximum());
    if (!task.unit.isEmpty())
        m_actualQuantity->setSuffix(QStringLiteral(" %1").arg(task.unit));
    configureButtons(this, ui.buttons, tr("Подтвердить"));
    if (m_scannedCode)
        m_scannedCode->setFocus();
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
    Ui::SettingsDialog ui;
    ui.setupUi(this);
    m_reducedMotion = ui.reducedMotion;
    m_reducedMotion->setChecked(Theme::instance().reducedMotion());
    m_baseUrl = ui.baseUrl;
    m_baseUrl->setText(config->baseUrl());
    m_importDataset = ui.importDatasetButton;
    m_exportDataset = ui.exportDatasetButton;
    m_datasetMessage = ui.datasetMessage;
    ui.datasetServer->setText(tr("Сервер: %1").arg(config->baseUrl()));
    connect(m_importDataset, &QPushButton::clicked, this, &SettingsDialog::importDatasetRequested);
    connect(m_exportDataset, &QPushButton::clicked, this, &SettingsDialog::exportDatasetRequested);
    connect(m_baseUrl, &QLineEdit::textChanged, this, &SettingsDialog::updateDatasetControls);
    updateDatasetControls();
    configureButtons(this, ui.buttons, tr("Сохранить"));
}

void SettingsDialog::setDatasetAction(DatasetAction action, const QString &message)
{
    m_datasetAction = action;
    m_operationMessage = message;
    updateDatasetControls();
}

void SettingsDialog::updateDatasetControls()
{
    const bool saved = m_baseUrl->text().trimmed() == m_config->baseUrl();
    const bool idle = m_datasetAction == DatasetAction::Idle;
    m_baseUrl->setReadOnly(!idle);
    m_importDataset->setEnabled(idle && saved);
    m_exportDataset->setEnabled(idle && saved);
    m_importDataset->setText(m_datasetAction == DatasetAction::Importing ? tr("Загрузка…") : tr("Загрузить датасет…"));
    m_exportDataset->setText(m_datasetAction == DatasetAction::Exporting ? tr("Выгрузка…") : tr("Выгрузить датасет…"));
    const QString text = saved ? m_operationMessage : tr("Сначала сохраните адрес сервера.");
    m_datasetMessage->setText(text);
    m_datasetMessage->setVisible(!text.isEmpty());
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

    Theme::instance().setReducedMotion(m_reducedMotion->isChecked());
    if (baseUrl != m_config->baseUrl()) {
        m_config->setBaseUrl(baseUrl);
        m_config->save();
    }
    QDialog::accept();
}
