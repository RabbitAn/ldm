#pragma once

#include <QAbstractTableModel>

class DownloadManager;

// 任务列表模型
class DownloadTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column {
        ColName = 0,
        ColSize,
        ColProgress,
        ColSpeed,
        ColStatus,
        ColDesc,
        ColCount
    };
    // 自定义角色
    enum Roles {
        PercentRole = Qt::UserRole + 1, // 0-100
        TaskIdRole = Qt::UserRole + 2
    };

    explicit DownloadTableModel(DownloadManager* mgr, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    QString taskIdAt(int row) const;

public slots:
    void onTasksChanged();
    void onProgressUpdated();

private:
    DownloadManager* m_mgr = nullptr;
};
