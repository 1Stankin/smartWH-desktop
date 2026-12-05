#include "services.h"
#include "apiclient.h"
#include "domain.h"
#include "jsoncodec.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSaveFile>
#include <QUrl>
#include <QUrlQuery>

namespace {

QString encodedId(const QString &id)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(id));
}

}

WarehouseService::WarehouseService(ApiClient *api, QObject *parent)
    : QObject(parent)
    , m_api(api)
{
}

void WarehouseService::loadState(RefreshMode mode)
{
    const quint64 generation = m_api->serverGeneration();
    if (m_stateLoading == generation) {
        if (mode == RefreshMode::AfterMutation)
            m_stateRefreshPending = true;
        return;
    }
    m_stateLoading = generation;
    m_stateRefreshPending = false;

    QNetworkReply *reply = m_api->get(QStringLiteral("state"));
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;
        m_stateLoading.reset();
        if (m_stateRefreshPending) {
            loadState();
            return;
        }
        if (!ApiClient::isSuccess(reply)) {
            emit requestFailed(tr("Не удалось получить состояние склада"),
                               ApiClient::errorMessage(reply));
            return;
        }

        bool ok = false;
        QString error;
        const WarehouseMap map = JsonCodec::stateFromPayload(reply->readAll(), &ok, &error);
        if (!ok) {
            emit requestFailed(tr("Не удалось получить состояние склада"), error);
            return;
        }
        emit stateLoaded(map);
    });
}

void WarehouseService::loadProducts()
{
    const quint64 generation = m_api->serverGeneration();
    if (m_productsLoading == generation)
        return;

    m_productsLoading = generation;
    m_products.clear();
    m_productSkus.clear();
    loadProductsPage(generation, 0);
}

void WarehouseService::exportDataset(const QString &path)
{
    const quint64 generation = m_api->serverGeneration();
    QNetworkReply *reply = m_api->get(QStringLiteral("dataset/export"));
    connect(reply, &QNetworkReply::finished, this, [this, reply, path, generation] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;
        if (!ApiClient::isSuccess(reply)) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            emit datasetExportFailed(status == 404 || status == 405
                ? tr("Сервер не поддерживает выгрузку датасетов. Проверьте адрес и версию бэкенда.")
                : ApiClient::errorMessage(reply));
            return;
        }
        const QByteArray payload = reply->readAll();
        const QJsonObject seed = JsonCodec::objectFromPayload(payload, nullptr, nullptr);
        if (!seed.value(QStringLiteral("cells")).isArray() || !seed.value(QStringLiteral("products")).isArray()
            || !seed.value(QStringLiteral("stock")).isArray()) {
            emit datasetExportFailed(tr("Сервер вернул некорректный датасет."));
            return;
        }
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(payload) != payload.size() || !file.commit()) {
            emit datasetExportFailed(tr("Не удалось сохранить файл «%1». %2").arg(path, file.errorString()));
            return;
        }
        emit datasetExported(path);
    });
}

void WarehouseService::importDataset(const QByteArray &body, const QByteArray &contentType)
{
    const quint64 generation = m_api->serverGeneration();
    QNetworkReply *reply = m_api->post(QStringLiteral("dataset/import"), body, contentType);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;
        if (!ApiClient::isSuccess(reply)) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 404 || status == 405) {
                emit datasetImportFailed(tr("Сервер не поддерживает загрузку датасетов. Проверьте адрес и версию бэкенда."));
            } else if (status == 0) {
                emit datasetImportFailed(tr("Нет ответа сервера. Обновите склад перед повторной загрузкой. %1")
                                             .arg(ApiClient::errorMessage(reply)));
            } else {
                emit datasetImportFailed(ApiClient::errorMessage(reply));
            }
            return;
        }

        const QJsonObject result = JsonCodec::objectFromPayload(reply->readAll(), nullptr, nullptr);
        const int cells = result.value(QStringLiteral("cells")).toInt(-1);
        const int products = result.value(QStringLiteral("products")).toInt(-1);
        const int stockRows = result.value(QStringLiteral("stock_rows")).toInt(-1);
        const int units = result.value(QStringLiteral("units")).toInt(-1);
        if (!result.value(QStringLiteral("ok")).toBool() || cells < 0 || products < 0
            || stockRows < 0 || units < 0 || result.value(QStringLiteral("reset_token")).toString().isEmpty()) {
            emit datasetImportFailed(tr("Сервер не вернул результат импорта. Обновите склад перед повторной загрузкой."));
            return;
        }
        emit datasetImported(cells, products, stockRows, units);
    });
}

void WarehouseService::loadProductsPage(quint64 generation, int offset)
{
    constexpr int pageSize = 500;
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("limit"), QString::number(pageSize));
    query.addQueryItem(QStringLiteral("offset"), QString::number(offset));

    QNetworkReply *reply = m_api->get(QStringLiteral("products"), query);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, offset] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;

        if (!ApiClient::isSuccess(reply)) {
            m_productsLoading.reset();
            emit requestFailed(tr("Не удалось загрузить товары"), ApiClient::errorMessage(reply));
            return;
        }

        bool ok = false;
        QString error;
        const QJsonObject page = JsonCodec::objectFromPayload(reply->readAll(), &ok, &error);
        const QJsonValue products = page.value(QStringLiteral("products"));
        const int count = page.value(QStringLiteral("count")).toInt(-1);
        if (!ok || !products.isArray() || count < 0) {
            m_productsLoading.reset();
            emit requestFailed(tr("Не удалось загрузить товары"),
                               ok ? tr("Некорректный ответ каталога.") : error);
            return;
        }

        const QJsonArray rows = products.toArray();
        for (const QJsonValue &value : rows) {
            const Product product = JsonCodec::productFromJson(value.toObject());
            if (!product.sku.isEmpty() && !m_productSkus.contains(product.sku)) {
                m_productSkus.insert(product.sku);
                m_products.append(product);
            }
        }

        const int nextOffset = offset + rows.size();
        if (!rows.isEmpty() && nextOffset < count) {
            loadProductsPage(generation, nextOffset);
            return;
        }

        m_productsLoading.reset();
        if (m_products.size() != count) {
            emit requestFailed(tr("Не удалось загрузить товары"),
                               tr("Каталог изменился во время загрузки. Обновите список."));
            return;
        }
        emit productsLoaded(m_products);
    });
}

TaskService::TaskService(ApiClient *api, QObject *parent)
    : QObject(parent)
    , m_api(api)
{
}

void TaskService::loadTasks(RefreshMode mode)
{
    const quint64 generation = m_api->serverGeneration();
    if (m_tasksLoading == generation) {
        if (mode == RefreshMode::AfterMutation)
            m_tasksRefreshPending = true;
        return;
    }
    m_tasksLoading = generation;
    m_tasksRefreshPending = false;

    QNetworkReply *reply = m_api->get(QStringLiteral("tasks"));
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;
        m_tasksLoading.reset();
        if (m_tasksRefreshPending) {
            loadTasks();
            return;
        }
        if (!ApiClient::isSuccess(reply)) {
            emit requestFailed(tr("Не удалось загрузить задания"), ApiClient::errorMessage(reply));
            return;
        }

        bool ok = false;
        QString error;
        const QJsonArray array = JsonCodec::arrayFromPayload(reply->readAll(), &ok, &error);
        if (!ok) {
            emit requestFailed(tr("Не удалось загрузить задания"), error);
            return;
        }

        QList<Task> tasks;
        tasks.reserve(array.size());
        for (const QJsonValue &value : array) {
            if (value.isObject())
                tasks.append(JsonCodec::taskFromJson(value.toObject()));
        }
        emit tasksLoaded(tasks);
    });
}

void TaskService::createTask(const TaskDraft &draft)
{
    QNetworkReply *reply = m_api->post(QStringLiteral("tasks"),
                                      JsonCodec::taskDraftToJson(draft));
    connect(reply, &QNetworkReply::finished, this, [this, reply, draft, generation = m_api->serverGeneration()] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;
        if (!ApiClient::isSuccess(reply)) {
            emit operationFailed(tr("Не удалось создать задание"), ApiClient::errorMessage(reply));
            return;
        }

        bool ok = false;
        QString error;
        const QJsonObject object = JsonCodec::objectFromPayload(reply->readAll(), &ok, &error);
        Task task;
        if (ok && !object.isEmpty())
            task = JsonCodec::taskFromJson(object);
        if (task.id.isEmpty()) {
            task.type = draft.type;
            task.typeLabel = taskTypeLabel(draft.type);
            task.sku = draft.sku;
            task.productName = draft.productName;
            task.fromAddress = draft.fromAddress;
            task.toAddress = draft.toAddress;
            task.quantity = draft.quantity;
        }
        emit taskCreated(task);
    });
}

void TaskService::confirmTask(const QString &taskId, const QString &scannedCode,
                              int actualQuantity)
{
    QJsonObject body;
    if (!scannedCode.trimmed().isEmpty())
        body.insert(QStringLiteral("scanned_code"), scannedCode.trimmed());
    body.insert(QStringLiteral("actual_qty"), actualQuantity);

    QNetworkReply *reply = m_api->post(
        QStringLiteral("tasks/%1/confirm").arg(encodedId(taskId)), body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, taskId, actualQuantity, generation = m_api->serverGeneration()] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;
        if (!ApiClient::isSuccess(reply)) {
            emit operationFailed(tr("Не удалось подтвердить задание"),
                                 ApiClient::errorMessage(reply));
            return;
        }

        bool ok = false;
        QString error;
        const QJsonObject object = JsonCodec::objectFromPayload(reply->readAll(), &ok, &error);
        if (!ok) {
            emit operationFailed(tr("Не удалось подтвердить задание"), error);
            return;
        }

        const bool success = object.value(QStringLiteral("ok")).toBool(false);
        if (!success) {
            const QString reason = object.value(QStringLiteral("code")).toString(
                object.value(QStringLiteral("reason")).toString());
            const QString message = object.value(QStringLiteral("message")).toString();
            if (reason == QStringLiteral("already_done"))
                emit taskConfirmed(taskId, 0, true, message);
            else
                emit operationFailed(tr("Не удалось подтвердить задание"),
                                     message.isEmpty() ? tr("Некорректный ответ сервера.") : message);
            return;
        }

        emit taskConfirmed(taskId, object.value(QStringLiteral("moved")).toInt(actualQuantity),
                           false, {});
    });
}

void TaskService::cancelTask(const QString &taskId)
{
    QNetworkReply *reply = m_api->post(
        QStringLiteral("tasks/%1/cancel").arg(encodedId(taskId)), QJsonObject());
    connect(reply, &QNetworkReply::finished, this, [this, reply, taskId, generation = m_api->serverGeneration()] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;
        if (!ApiClient::isSuccess(reply)) {
            emit operationFailed(tr("Не удалось отменить задание"),
                                 ApiClient::errorMessage(reply));
            return;
        }

        bool ok = false;
        QString error;
        const QJsonObject object = JsonCodec::objectFromPayload(reply->readAll(), &ok, &error);
        if (!ok) {
            emit operationFailed(tr("Не удалось отменить задание"), error);
            return;
        }
        emit taskCancelled(taskId, object.value(QStringLiteral("already")).toBool(false),
                           object.value(QStringLiteral("message")).toString());
    });
}

void TaskService::deleteTask(const QString &taskId)
{
    const quint64 generation = m_api->serverGeneration();
    QNetworkReply *reply = m_api->deleteResource(QStringLiteral("tasks/%1").arg(encodedId(taskId)));
    connect(reply, &QNetworkReply::finished, this, [this, reply, taskId, generation] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;
        const QString title = tr("Не удалось удалить задание");
        if (!ApiClient::isSuccess(reply)) {
            emit operationFailed(title, ApiClient::errorMessage(reply));
            return;
        }

        bool ok = false;
        QString error;
        const QJsonObject object = JsonCodec::objectFromPayload(reply->readAll(), &ok, &error);
        if (!ok) {
            emit operationFailed(title, error);
            return;
        }
        const QJsonValue already = object.value(QStringLiteral("already"));
        if (!object.value(QStringLiteral("ok")).toBool() || !already.isBool()
            || object.value(QStringLiteral("deleted")).toVariant().toString() != taskId) {
            emit operationFailed(title, tr("Сервер не подтвердил удаление задания #%1.").arg(taskId));
            return;
        }
        emit taskDeleted(taskId, already.toBool());
    });
}

LogService::LogService(ApiClient *api, QObject *parent)
    : QObject(parent)
    , m_api(api)
{
}

void LogService::loadLog(RefreshMode mode)
{
    const quint64 generation = m_api->serverGeneration();
    if (m_logLoading == generation) {
        if (mode == RefreshMode::AfterMutation)
            m_logRefreshPending = true;
        return;
    }
    m_logLoading = generation;
    m_logRefreshPending = false;

    QUrlQuery query;
    query.addQueryItem(QStringLiteral("limit"), QStringLiteral("100"));
    QNetworkReply *reply = m_api->get(QStringLiteral("log"), query);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_api->serverGeneration())
            return;
        m_logLoading.reset();
        if (m_logRefreshPending) {
            loadLog();
            return;
        }
        if (!ApiClient::isSuccess(reply)) {
            emit requestFailed(tr("Не удалось загрузить журнал"), ApiClient::errorMessage(reply));
            return;
        }

        bool ok = false;
        QString error;
        const QJsonArray array = JsonCodec::arrayFromPayload(reply->readAll(), &ok, &error);
        if (!ok) {
            emit requestFailed(tr("Не удалось загрузить журнал"), error);
            return;
        }

        QList<LogEntry> entries;
        entries.reserve(array.size());
        for (const QJsonValue &value : array) {
            if (value.isObject())
                entries.append(JsonCodec::logEntryFromJson(value.toObject()));
        }
        emit logLoaded(entries);
    });
}
