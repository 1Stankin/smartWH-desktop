#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class QTableView;
class LogTableModel;

class JournalPage : public QWidget
{
    Q_OBJECT

public:
    explicit JournalPage(QWidget *parent = nullptr);

    void setEntriesModel(LogTableModel *model);
    void setSummary(int count);

signals:
    void refreshRequested();

private:
    QTableView *m_entries = nullptr;
    QLabel *m_summary = nullptr;
    QPushButton *m_refresh = nullptr;
};
