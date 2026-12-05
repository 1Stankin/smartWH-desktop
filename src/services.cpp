#include "services.h"
#include "apiclient.h"
#include "domain.h"
#include "jsoncodec.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkReply>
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

void WarehouseService::loadState()
{
    if (m_stateLoading)
        return;
    m_stateLoading = true;

    QNetworkReply *reply = m_api->get(QStringLiteral("state"));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_stateLoading = false;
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

void WarehouseService::searchProducts(const QString &query)
{
    const quint64 requestId = ++m_productsRequest;
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("q"), query.trimmed());
    urlQuery.addQueryItem(QStringLiteral("limit"), QStringLiteral("500"));

    QNetworkReply *reply = m_api->get(QStringLiteral("products"), urlQuery);
    connect(reply, &QNetworkReply::finished, this, [this, reply, requestId] {
        reply->deleteLater();
        if (requestId != m_productsRequest)
            return;
        if (!ApiClient::isSuccess(reply)) {
            emit requestFailed(tr("Не удалось загрузить товары"), ApiClient::errorMessage(reply));
            return;
        }

        bool ok = false;
        QString error;
        const QJsonArray array = JsonCodec::arrayFromPayload(reply->readAll(), &ok, &error);
        if (!ok) {
            emit requestFailed(tr("Не удалось загрузить товары"), error);
            return;
        }

        QList<Product> products;
        products.reserve(array.size());
        for (const QJsonValue &value : array) {
            if (value.isObject())
                products.append(JsonCodec::productFromJson(value.toObject()));
        }
        emit productsLoaded(products);
    });
}

TaskService::TaskService(ApiClient *api, QObject *parent)
    : QObject(parent)
    , m_api(api)
{
}

void TaskService::loadTasks(const QString &statusKey)
{
    if (m_tasksLoading)
        return;
    m_tasksLoading = true;

    QUrlQuery query;
    if (!statusKey.isEmpty())
        query.addQueryItem(QStringLiteral("status"), statusKey);

    QNetworkReply *reply = m_api->get(QStringLiteral("tasks"), query);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_tasksLoading = false;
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
    connect(reply, &QNetworkReply::finished, this, [this, reply, draft] {
        reply->deleteLater();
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
    connect(reply, &QNetworkReply::finished, this, [this, reply, taskId, actualQuantity] {
        reply->deleteLater();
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
            emit taskConfirmed(taskId, 0, reason == QStringLiteral("already_done"),
                               object.value(QStringLiteral("message")).toString());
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
    connect(reply, &QNetworkReply::finished, this, [this, reply, taskId] {
        reply->deleteLater();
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

LogService::LogService(ApiClient *api, QObject *parent)
    : QObject(parent)
    , m_api(api)
{
}

void LogService::loadLog(int limit)
{
    if (m_logLoading)
        return;
    m_logLoading = true;

    QUrlQuery query;
    query.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    QNetworkReply *reply = m_api->get(QStringLiteral("log"), query);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_logLoading = false;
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
