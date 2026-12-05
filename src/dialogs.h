#pragma once

#include "types.h"

#include <QDialog>

class AppConfig;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

class TaskDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TaskDialog(const QList<Product> &products, const TaskDraft &preset = {},
                        QWidget *parent = nullptr);

    TaskDraft draft() const;

protected:
    void accept() override;

private:
    void updateAddressFields();

    QList<Product> m_products;
    QComboBox *m_type = nullptr;
    QComboBox *m_product = nullptr;
    QSpinBox *m_quantity = nullptr;
    QLineEdit *m_from = nullptr;
    QLineEdit *m_to = nullptr;
    QPushButton *m_ok = nullptr;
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

protected:
    void accept() override;

private:
    AppConfig *m_config = nullptr;
    QLineEdit *m_baseUrl = nullptr;
};
