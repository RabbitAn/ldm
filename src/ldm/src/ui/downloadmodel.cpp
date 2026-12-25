#include "downloadmodel.h"

#include <QColor>

#include "core/downloadmanager.h"
#include "format.h"
#include "ui/theme.h"

DownloadTableModel::DownloadTableModel(DownloadManager* mgr, QObject* parent)
    : QAbstractTableModel(parent), m_mgr(mgr)
{
}

int DownloadTableModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid())
        return 0;
    return m_mgr->tasks().size();
}

int DownloadTableModel::columnCount(const QModelIndex& parent) const
{
    if (parent.isValid())
        return 0;
    return ColCount;
}

QString DownloadTableModel::taskIdAt(int row) const
{
    if (row < 0 || row >= m_mgr->tasks().size())
        return QString();
    return m_mgr->tasks().at(row).id;
}

QVariant DownloadTableModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_mgr->tasks().size())
        return QVariant();
    const DownloadTask& t = m_mgr->tasks().at(index.row());

    const int col = index.column();
    const bool isHls = t.type == QLatin1String("hls");
    if (role == PercentRole) {
        if (t.status == TaskStatus::Completed)
            return 100;
        if (isHls) {
            if (!t.hlsParts.isEmpty())
                return qBound(0, t.hlsPartsDone * 100 / t.hlsParts.size(), 100);
            return -1;
        }
        if (t.size > 0)
            return static_cast<int>(qBound<qint64>(0, t.downloaded * 100 / t.size, 100));
        return -1;
    }
    if (role == TaskIdRole)
        return t.id;
    if (role == StatusRole)
        return static_cast<int>(t.status);
    if (role == ErrorTextRole)
        return t.errorText;
    if (role == SpeedRole)
        return t.speed;
    if (role == SizeRole)
        return t.size;
    if (role == DownloadedRole)
        return t.downloaded;
    if (role == HlsRole)
        return isHls;
    if (role == UrlRole)
        return t.url;
    if (role == StatusDetailRole)
        return t.statusDetail;
    if (role == HashStateRole)
        return t.hashState;
    if (role == Md5Role)
        return t.md5;
    if (role == Sha256Role)
        return t.sha256;
    if (role == ExpectedHashRole)
        return t.expectedHash;
    if (role == HashAlgorithmRole)
        return t.hashAlgorithm;
    if (role == SegmentProgressRole) {
        QVariantList list;
        list.reserve(t.segments.size());
        for (const Segment& s : t.segments) {
            if (t.status == TaskStatus::Completed) {
                list.append(1.0);
            } else if (s.length() > 0) {
                list.append(qBound<qreal>(0.0, static_cast<qreal>(s.done) / s.length(), 1.0));
            } else {
                list.append(0.0);
            }
        }
        return list;
    }

    if (role == Qt::DisplayRole) {
        switch (col) {
        case ColName:
            return t.fileName;
        case ColSize:
            if (isHls) {
                if (t.hlsParts.isEmpty())
                    return QStringLiteral("-");
                return QStringLiteral("%1 / %2 段").arg(t.hlsPartsDone).arg(t.hlsParts.size());
            }
            return Fmt::size(t.size);
        case ColProgress: {
            if (isHls) {
                if (t.hlsParts.isEmpty())
                    return QString();
                const int p = t.status == TaskStatus::Completed
                                  ? 100
                                  : qBound(0, t.hlsPartsDone * 100 / t.hlsParts.size(), 100);
                return QStringLiteral("%1%").arg(p);
            }
            if (t.status == TaskStatus::Completed)
                return QStringLiteral("100%");
            if (t.size > 0) {
                const int p = static_cast<int>(qBound<qint64>(0, t.downloaded * 100 / t.size, 100));
                return QStringLiteral("%1%").arg(p);
            }
            if (t.status == TaskStatus::Downloading)
                return Fmt::size(t.downloaded);
            return QString();
        }
        case ColSpeed:
            return t.status == TaskStatus::Downloading ? Fmt::speed(t.speed) : QString();
        case ColStatus:
            if (t.status == TaskStatus::Completed && t.hashState == QLatin1String("computing"))
                return QStringLiteral("校验中");
            if (t.status == TaskStatus::Error && !t.errorText.isEmpty())
                return t.errorText;
            return statusText(t.status);
        case ColDesc:
            return !t.description.isEmpty() ? t.description : t.url;
        default:
            break;
        }
    } else if (role == Qt::ToolTipRole) {
        QString tip = t.url;
        if (!t.targetPath.isEmpty())
            tip += QStringLiteral("\n保存到：") + t.targetPath;
        if (t.size > 0) {
            const QString rem = Fmt::timeLeft(t.size - t.downloaded, t.speed);
            if (!rem.isEmpty())
                tip += QStringLiteral("\n剩余时间：") + rem;
        }
        if (!t.errorText.isEmpty())
            tip += QStringLiteral("\n错误：") + t.errorText;
        // 哈希信息仅在对应字段非空时追加
        if (!t.md5.isEmpty())
            tip += QStringLiteral("\nMD5：") + t.md5;
        if (!t.sha256.isEmpty())
            tip += QStringLiteral("\nSHA-256：") + t.sha256;
        if (!t.expectedHash.isEmpty()) {
            tip += QStringLiteral("\n期望值：") + t.expectedHash;
            if (!t.hashAlgorithm.isEmpty())
                tip += QStringLiteral("（%1）").arg(t.hashAlgorithm);
        }
        if (!t.hashState.isEmpty()) {
            QString result;
            if (t.hashState == QLatin1String("verified"))
                result = QStringLiteral("通过");
            else if (t.hashState == QLatin1String("computed"))
                result = QStringLiteral("已计算");
            else if (t.hashState == QLatin1String("mismatch"))
                result = QStringLiteral("不一致");
            else if (t.hashState == QLatin1String("computing"))
                result = QStringLiteral("校验中");
            if (!result.isEmpty())
                tip += QStringLiteral("\n校验结果：") + result;
        }
        return tip;
    } else if (role == Qt::TextAlignmentRole) {
        if (col == ColSize || col == ColSpeed || col == ColProgress)
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    } else if (role == Qt::ForegroundRole) {
        if (col == ColStatus) {
            if (t.status == TaskStatus::Completed && t.hashState == QLatin1String("computing"))
                return Theme::Accent;
            if (t.status == TaskStatus::Error)
                return Theme::Danger;
            if (t.status == TaskStatus::Completed)
                return Theme::Success;
        }
    }
    return QVariant();
}

QVariant DownloadTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColName:     return QStringLiteral("文件名");
    case ColSize:     return QStringLiteral("大小");
    case ColProgress: return QStringLiteral("进度");
    case ColSpeed:    return QStringLiteral("速度");
    case ColStatus:   return QStringLiteral("状态");
    case ColDesc:     return QStringLiteral("描述 / 地址");
    default:          return QVariant();
    }
}

void DownloadTableModel::onTasksChanged()
{
    beginResetModel();
    endResetModel();
}

void DownloadTableModel::onProgressUpdated()
{
    if (rowCount() > 0)
        emit dataChanged(index(0, 0), index(rowCount() - 1, ColCount - 1));
}
