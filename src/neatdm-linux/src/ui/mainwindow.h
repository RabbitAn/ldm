#pragma once

#include <QMainWindow>
#include <QStringList>
#include <QStyledItemDelegate>

class CaptionButton;
class DownloadManager;
class DownloadTableModel;
class ExtensionServer;
class QAction;
class QLabel;
class QPushButton;
class QStackedWidget;
class QSystemTrayIcon;
class QTableView;
class QTimer;
class TitleBar;

// 任务行委托：按真实列绘制每条任务（文件名、大小、分段进度、速度、状态、描述）
class TaskRowDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit TaskRowDelegate(QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

// 主窗口（无系统外框，自绘标题栏与窗口按钮）
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow(DownloadManager* mgr, ExtensionServer* server, QWidget* parent = nullptr);
    ~MainWindow() override;

    // 最大化 / 还原切换（标题栏双击与最大化按钮共用）
    void toggleMaximize();
    // 重复启动时由已运行实例调用：从托盘/最小化恢复并激活窗口
    void showFromSecondInstance();
    // 主题切换后刷新自绘图标与托盘图标
    void onThemeChanged();

protected:
    void closeEvent(QCloseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onAdd();
    void onPause();
    void onResume();
    void onRemove();
    void onSettings();
    void onTasksChanged();
    void onTaskAdded(const QString& id);
    void onProgressUpdated();
    void onSelectionChanged();
    void onDoubleClicked(const QModelIndex& index);
    void onContextMenu(const QPoint& pos);

private:
    QString selectedTaskId() const;
    QStringList selectedTaskIds() const;
    void updateStatusBar();
    void updateActions();
    void setupTray();
    void updateTrayIcon();
    void refreshThemeIcons();
    Qt::Edges edgesAt(const QPoint& globalPos) const;

    DownloadManager* m_mgr = nullptr;
    ExtensionServer* m_server = nullptr;
    DownloadTableModel* m_model = nullptr;
    QTableView* m_table = nullptr;
    QStackedWidget* m_stack = nullptr;
    QWidget* m_emptyPage = nullptr;
    TitleBar* m_titleBar = nullptr;
    CaptionButton* m_btnMin = nullptr;
    CaptionButton* m_btnMax = nullptr;
    CaptionButton* m_btnClose = nullptr;
    QAction* m_actAdd = nullptr;
    QAction* m_actSelectAll = nullptr;
    QAction* m_actPause = nullptr;
    QAction* m_actResume = nullptr;
    QAction* m_actRemove = nullptr;
    QPushButton* m_btnAdd = nullptr;
    QPushButton* m_btnPause = nullptr;
    QPushButton* m_btnResume = nullptr;
    QPushButton* m_btnRemove = nullptr;
    QPushButton* m_btnSettings = nullptr;
    QLabel* m_lblStatusLeft = nullptr;
    QLabel* m_lblSpeed = nullptr;
    QLabel* m_lblPort = nullptr;
    QLabel* m_dotPort = nullptr;
    QSystemTrayIcon* m_tray = nullptr;
    QTimer* m_trayTimer = nullptr;
    QTimer* m_trayFlashTimer = nullptr;
    qint64 m_trayFlashUntil = 0;
    int m_trayFrame = 0;
    int m_trayIconKey = -1;
    QString m_trayTooltip;
    bool m_quitting = false;
    // 无窗口管理器支持时的边缘缩放兜底状态
    bool m_resizing = false;
    Qt::Edges m_resizeEdges;
    QRect m_resizeStartGeom;
    QPoint m_resizeStartGlobal;
};
