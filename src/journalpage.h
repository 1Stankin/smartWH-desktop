#pragma once

#include <QWidget>

class QLabel;
class QTableView;
class LogTableModel;

class JournalPage : public QWidget
{
    Q_OBJECT

public:
    explicit JournalPage(QWidget *parent = nullptr);

    void setEntriesModel(LogTableModel *model);
    QString selectedEntryId() const;
    void selectEntry(const QString &id);
    void setSummary(int count);

private:
    QTableView *m_entries = nullptr;
    QLabel *m_summary = nullptr;
};
