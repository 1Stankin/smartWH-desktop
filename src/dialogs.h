#pragma once

#include "types.h"

#include <QComboBox>
#include <QDialog>
#include <QHash>

class ApiClient;
class AppConfig;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTimer;

class ProductComboBox : public QComboBox
{
public:
    using QComboBox::QComboBox;
    void showPopup() override;
};

class TaskDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TaskDialog(const QList<Product> &products,
                        const QHash<QString, int> &availableAtSource,
                        const QHash<QString, int> &freeCapacityAtTarget,
                        const TaskDraft &preset = {}, QWidget *parent = nullptr,
                        ApiClient *api = nullptr);

    TaskDraft draft() const;

protected:
    void accept() override;

private:
    void updateAddressFields();
    void updateProductList();
    void updateAvailability();
    void updateTargetCapacity();
    void updateOkState();
    void schedulePlacementSuggestions();
    void loadPlacementSuggestions();

    QList<Product> m_products;
    QHash<QString, int> m_availableAtSource;
    QHash<QString, int> m_freeCapacityAtTarget;
    ApiClient *m_api = nullptr;
    QComboBox *m_type = nullptr;
    QComboBox *m_product = nullptr;
    QSpinBox *m_quantity = nullptr;
    QLineEdit *m_from = nullptr;
    QLineEdit *m_to = nullptr;
    QLabel *m_availability = nullptr;
    QLabel *m_capacityHint = nullptr;
    QPushButton *m_ok = nullptr;
    QWidget *m_placementSuggestions = nullptr;
    QLabel *m_suggestionsStatus = nullptr;
    QComboBox *m_suggestions = nullptr;
    QTimer *m_suggestionsTimer = nullptr;
    quint64 m_suggestionsRevision = 0;
};

class ConfirmDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ConfirmDialog(const Task &task, QWidget *parent = nullptr);

    QString scannedCode() const;
    int actualQuantity() const;

protected:
    void accept() override;

private:
    Task m_task;
    QLineEdit *m_scannedCode = nullptr;
    QSpinBox *m_actualQuantity = nullptr;
};

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(AppConfig *config, QWidget *parent = nullptr);
    void setDatasetAction(DatasetAction action, const QString &message = {});

signals:
    void importDatasetRequested();
    void exportDatasetRequested();

protected:
    void accept() override;

private:
    void updateDatasetControls();

    DatasetAction m_datasetAction = DatasetAction::Idle;
    QString m_operationMessage;
    QPushButton *m_importDataset = nullptr;
    QPushButton *m_exportDataset = nullptr;
    QLabel *m_datasetMessage = nullptr;
    AppConfig *m_config = nullptr;
    QLineEdit *m_baseUrl = nullptr;
    QCheckBox *m_reducedMotion = nullptr;
};
