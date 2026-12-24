#pragma once

#include <QMainWindow>
#include <QStyledItemDelegate>

class DownloadManager;
class DownloadTableModel;
class ExtensionServer;
class QAction;
class QLabel;
class QSystemTrayIcon;
class QTableView;

// 进度列委托：绘制进度条 + 百分比
class ProgressDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit ProgressDelegate(QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
};

// 主窗口
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow(DownloadManager* mgr, ExtensionServer* server, QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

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
    void updateStatusBar();
    void updateActions();
    void setupTray();
    static QIcon makeAppIcon();

    DownloadManager* m_mgr = nullptr;
    ExtensionServer* m_server = nullptr;
    DownloadTableModel* m_model = nullptr;
    QTableView* m_table = nullptr;
    QAction* m_actAdd = nullptr;
    QAction* m_actPause = nullptr;
    QAction* m_actResume = nullptr;
    QAction* m_actRemove = nullptr;
    QAction* m_actSettings = nullptr;
    QLabel* m_lblPort = nullptr;
    QLabel* m_lblCount = nullptr;
    QLabel* m_lblSpeed = nullptr;
    QSystemTrayIcon* m_tray = nullptr;
    bool m_quitting = false;
};
