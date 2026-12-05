#include "datasetfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>

namespace {

constexpr qint64 maxDatasetBytes = 16 * 1024 * 1024;

std::optional<QByteArray> readFile(const QString &path, qint64 bytesLeft, QString &error)
{
    QFile file(path);
    const QString name = QFileInfo(path).fileName();
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) {
        error = QObject::tr("Не удалось открыть «%1». Проверьте, что файл есть в выбранной папке и доступен для чтения.").arg(name);
        return std::nullopt;
    }
    if (file.size() <= bytesLeft) {
        const QByteArray data = file.read(bytesLeft + 1);
        if (file.error() != QFileDevice::NoError) {
            error = QObject::tr("Ошибка чтения «%1». %2").arg(name, file.errorString());
            return std::nullopt;
        }
        if (data.size() <= bytesLeft)
            return data;
    }
    error = QObject::tr("Датасет превышает лимит загрузки 16 МиБ.");
    return std::nullopt;
}

}

std::optional<DatasetFile> readDatasetFile(const QString &path, QString &error)
{
    const QFileInfo selected(path);
    const QString suffix = selected.suffix().toLower();
    if (suffix == QStringLiteral("zip") || suffix == QStringLiteral("json")) {
        auto data = readFile(path, maxDatasetBytes, error);
        if (!data)
            return std::nullopt;
        return DatasetFile{suffix == QStringLiteral("zip") ? QByteArrayLiteral("application/zip")
                                                           : QByteArrayLiteral("application/json"), *data};
    }

    const QStringList names{QStringLiteral("locations.csv"), QStringLiteral("products.csv"),
                            QStringLiteral("inventory_initial.csv")};
    if (!names.contains(selected.fileName(), Qt::CaseInsensitive)) {
        error = QObject::tr("Выберите JSON, ZIP или один из файлов набора: %1.").arg(names.join(QStringLiteral(", ")));
        return std::nullopt;
    }
    QJsonObject files;
    qint64 bytesLeft = maxDatasetBytes;
    for (const QString &name : names) {
        const QString filePath = name.compare(selected.fileName(), Qt::CaseInsensitive) == 0
            ? path : selected.dir().filePath(name);
        auto data = readFile(filePath, bytesLeft, error);
        if (!data)
            return std::nullopt;
        bytesLeft -= data->size();
        if (data->startsWith("\xEF\xBB\xBF"))
            data->remove(0, 3);
        const QString decoded = QString::fromUtf8(data->constData(), data->size());
        if (decoded.toUtf8() != *data) {
            error = QObject::tr("Сохраните «%1» в кодировке UTF-8.").arg(name);
            return std::nullopt;
        }
        files.insert(name, decoded);
    }
    const QByteArray body = QJsonDocument(QJsonObject{{QStringLiteral("csv"), files}})
                                .toJson(QJsonDocument::Compact);
    if (body.size() > maxDatasetBytes) {
        error = QObject::tr("Набор CSV в формате запроса превышает 16 МиБ. Выберите ZIP с этими файлами.");
        return std::nullopt;
    }
    return DatasetFile{QByteArrayLiteral("application/json"), body};
}
