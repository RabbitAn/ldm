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
        TaskIdRole = Qt::UserRole + 2,
        StatusRole = Qt::UserRole + 3,  // TaskStatus 枚举值
        ErrorTextRole = Qt::UserRole + 4,
        SpeedRole = Qt::UserRole + 5,   // 字节/秒
        SizeRole = Qt::UserRole + 6,    // 总大小，未知为 -1
        DownloadedRole = Qt::UserRole + 7,
        HlsRole = Qt::UserRole + 8,
        UrlRole = Qt::UserRole + 9,
        StatusDetailRole = Qt::UserRole + 10,
        HashStateRole = Qt::UserRole + 11,
        Md5Role = Qt::UserRole + 12,
        Sha256Role = Qt::UserRole + 13,
        ExpectedHashRole = Qt::UserRole + 14,
        HashAlgorithmRole = Qt::UserRole + 15,
        SegmentProgressRole = Qt::UserRole + 16 // 各分段完成比例（0.0-1.0）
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
