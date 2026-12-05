#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

struct DatasetFile {
    QByteArray contentType;
    QByteArray payload;
};

std::optional<DatasetFile> readDatasetFile(const QString &path, QString &error);
