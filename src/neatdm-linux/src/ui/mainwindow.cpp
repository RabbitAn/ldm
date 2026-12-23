#include "mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QStatusBar>
#include <QSystemTrayIcon>
#include <QTableView>
#include <QTimer>
#include <QToolBar>
#include <QUrl>

#include "adddialog.h"
#include "core/downloadmanager.h"
#include "core/settings.h"
#include "downloadmodel.h"
#include "ext/websocketserver.h"
#include "format.h"
#include "settingsdialog.h"

ProgressDelegate::ProgressDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

void ProgressDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                             const QModelIndex& index) const
{
    painter->save();
    // 背景
    if (option.state & QStyle::State_Selected)
        painter->fillRect(option.rect, option.palette.highlight());
    else
        painter->fillRect(option.rect, option.palette.base());

    const int percent = index.data(DownloadTableModel::PercentRole).toInt();
    const QRect r = option.rect.adjusted(4, 5, -4, -5);

    painter->setRenderHint(QPainter::Antialiasing, true);
    if (percent >= 0) {
        QColor bg(0xE4, 0xE8, 0xEE);
        QColor fg(0x3D, 0x8B, 0xE0);
        if (percent >= 100)
            fg = QColor(0x2E, 0xA0, 0x5B);
        painter->setPen(Qt::NoPen);
        painter->setBrush(bg);
        painter->drawRoundedRect(r, 4, 4);
        if (percent > 0) {
            QRect fill = r;
            fill.setWidth(qMax(2, r.width() * percent / 100));
            painter->setBrush(fg);
            painter->drawRoundedRect(fill, 4, 4);
        }
        painter->setPen(QColor(0x22, 0x22, 0x22));
        painter->drawText(r, Qt::AlignCenter, QStringLiteral("%1%").arg(percent));
    } else {
        const QString text = index.data(Qt::DisplayRole).toString();
        painter->setPen(option.palette.text().color());
        painter->drawText(r, Qt::AlignRight | Qt::AlignVCenter, text);
    }
    painter->restore();
}

MainWindow::MainWindow(DownloadManager* mgr, ExtensionServer* server, QWidget* parent)
    : QMainWindow(parent), m_mgr(mgr), m_server(server)
{
    setWindowTitle(QStringLiteral("Neat Download Manager for Linux"));
    setWindowIcon(makeAppIcon());
    resize(1000, 620);

    // 菜单
    QMenu* fileMenu = menuBar()->addMenu(QStringLiteral("文件(&F)"));
    QAction* actAddMenu = fileMenu->addAction(QStringLiteral("新建下载(&N)…"));
    actAddMenu->setShortcut(QKeySequence(QStringLiteral("Ctrl+N")));
    connect(actAddMenu, &QAction::triggered, this, &MainWindow::onAdd);
    fileMenu->addSeparator();
    QAction* actQuitMenu = fileMenu->addAction(QStringLiteral("退出(&Q)"));
    actQuitMenu->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
    connect(actQuitMenu, &QAction::triggered, this, [this]() {
        m_quitting = true;
        qApp->quit();
    });

    QMenu* helpMenu = menuBar()->addMenu(QStringLiteral("帮助(&H)"));
    QAction* actAbout = helpMenu->addAction(QStringLiteral("关于"));
    connect(actAbout, &QAction::triggered, this, [this]() {
        QMessageBox::about(
            this, QStringLiteral("关于"),
            QStringLiteral("<b>Neat Download Manager for Linux</b><br>"
                           "兼容 NDM 浏览器扩展（neatextension.v1 协议）的 Linux 下载器<br><br>"
                           "监听：127.0.0.1:10007/download<br>"
                           "在 Chrome / Firefox 中安装官方 NeatDownloadManager 扩展即可接管下载。"));
    });

    // 工具栏
    QToolBar* tb = addToolBar(QStringLiteral("主工具栏"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextOnly);

    m_actAdd = tb->addAction(QStringLiteral("新建下载"));
    connect(m_actAdd, &QAction::triggered, this, &MainWindow::onAdd);
    m_actResume = tb->addAction(QStringLiteral("继续"));
    connect(m_actResume, &QAction::triggered, this, &MainWindow::onResume);
    m_actPause = tb->addAction(QStringLiteral("暂停"));
    connect(m_actPause, &QAction::triggered, this, &MainWindow::onPause);
    m_actRemove = tb->addAction(QStringLiteral("删除"));
    connect(m_actRemove, &QAction::triggered, this, &MainWindow::onRemove);
    tb->addSeparator();
    m_actSettings = tb->addAction(QStringLiteral("设置"));
    connect(m_actSettings, &QAction::triggered, this, &MainWindow::onSettings);

    // 表格
    m_model = new DownloadTableModel(m_mgr, this);
    m_table = new QTableView(this);
    m_table->setModel(m_model);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(30);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->setColumnWidth(DownloadTableModel::ColName, 280);
    m_table->setColumnWidth(DownloadTableModel::ColSize, 90);
    m_table->setColumnWidth(DownloadTableModel::ColProgress, 130);
    m_table->setColumnWidth(DownloadTableModel::ColSpeed, 90);
    m_table->setColumnWidth(DownloadTableModel::ColStatus, 110);
    m_table->setItemDelegateForColumn(DownloadTableModel::ColProgress,
                                      new ProgressDelegate(m_table));
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table, &QTableView::customContextMenuRequested, this, &MainWindow::onContextMenu);
    connect(m_table, &QTableView::doubleClicked, this, &MainWindow::onDoubleClicked);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &MainWindow::onSelectionChanged);
    setCentralWidget(m_table);

    // 状态栏
    m_lblPort = new QLabel(this);
    m_lblCount = new QLabel(this);
    m_lblSpeed = new QLabel(this);
    statusBar()->addWidget(m_lblPort, 1);
    statusBar()->addPermanentWidget(m_lblCount);
    statusBar()->addPermanentWidget(m_lblSpeed);

    connect(m_mgr, &DownloadManager::tasksChanged, this, &MainWindow::onTasksChanged);
    connect(m_mgr, &DownloadManager::taskAdded, this, &MainWindow::onTaskAdded);
    connect(m_mgr, &DownloadManager::progressUpdated, this, &MainWindow::onProgressUpdated);
    connect(m_mgr, &DownloadManager::taskFinished, this, [this](const QString& id, bool ok) {
        if (!ok)
            return;
        const DownloadTask* t = m_mgr->findTask(id);
        if (t && Settings::instance().completionDialog) {
            QMessageBox::information(this, QStringLiteral("下载完成"),
                                     QStringLiteral("已完成：%1\n%2").arg(t->fileName, t->targetPath));
        }
    });
    connect(m_server, &ExtensionServer::clientCountChanged, this, &MainWindow::updateStatusBar);

    setupTray();
    updateActions();
    updateStatusBar();
}

MainWindow::~MainWindow() = default;

QIcon MainWindow::makeAppIcon()
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x2D, 0x6C, 0xD6));
    p.drawRoundedRect(4, 4, 56, 56, 12, 12);
    p.setBrush(Qt::white);
    QPolygon arrow;
    arrow << QPoint(32, 14) << QPoint(46, 32) << QPoint(37, 32) << QPoint(37, 44)
          << QPoint(27, 44) << QPoint(27, 32) << QPoint(18, 32);
    p.drawPolygon(arrow);
    p.drawRect(18, 48, 28, 4);
    p.end();
    return QIcon(pm);
}

void MainWindow::setupTray()
{
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return;
    m_tray = new QSystemTrayIcon(makeAppIcon(), this);
    m_tray->setToolTip(QStringLiteral("Neat Download Manager for Linux"));
    QMenu* menu = new QMenu(this);
    QAction* actShow = menu->addAction(QStringLiteral("显示主窗口"));
    connect(actShow, &QAction::triggered, this, [this]() {
        showNormal();
        raise();
        activateWindow();
    });
    QAction* actAdd = menu->addAction(QStringLiteral("新建下载…"));
    connect(actAdd, &QAction::triggered, this, [this]() {
        showNormal();
        raise();
        activateWindow();
        onAdd();
    });
    menu->addSeparator();
    QAction* actQuit = menu->addAction(QStringLiteral("退出"));
    connect(actQuit, &QAction::triggered, this, [this]() {
        m_quitting = true;
        qApp->quit();
    });
    m_tray->setContextMenu(menu);
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            if (isVisible() && !isMinimized()) {
                hide();
            } else {
                showNormal();
                raise();
                activateWindow();
            }
        }
    });
    connect(m_tray, &QSystemTrayIcon::messageClicked, this, [this]() {
        showNormal();
        raise();
        activateWindow();
    });
    m_tray->show();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!m_quitting && m_tray && Settings::instance().minimizeToTray) {
        hide();
        event->ignore();
        return;
    }
    event->accept();
    qApp->quit();
}

QString MainWindow::selectedTaskId() const
{
    const QModelIndex idx = m_table->currentIndex();
    if (!idx.isValid())
        return QString();
    return m_model->taskIdAt(idx.row());
}

void MainWindow::updateActions()
{
    const QString id = selectedTaskId();
    const DownloadTask* t = id.isEmpty() ? nullptr : m_mgr->findTask(id);
    m_actPause->setEnabled(t && (t->status == TaskStatus::Queued
                                 || t->status == TaskStatus::Probing
                                 || t->status == TaskStatus::Downloading));
    m_actResume->setEnabled(t && (t->status == TaskStatus::Paused
                                  || t->status == TaskStatus::Error));
    m_actRemove->setEnabled(t != nullptr);
}

void MainWindow::updateStatusBar()
{
    if (m_server->isListening()) {
        m_lblPort->setText(QStringLiteral("扩展服务：127.0.0.1:%1（已连接 %2）")
                               .arg(m_server->port()).arg(m_server->clientCount()));
    } else {
        m_lblPort->setText(QStringLiteral("扩展服务：未监听（端口 10007 被占用？）"));
    }
    m_lblCount->setText(QStringLiteral("任务：%1  活动：%2")
                            .arg(m_mgr->tasks().size()).arg(m_mgr->activeCount()));
    m_lblSpeed->setText(QStringLiteral("总速度：%1").arg(Fmt::speed(m_mgr->totalSpeed())));
}

void MainWindow::onTasksChanged()
{
    m_model->onTasksChanged(); // 任务列表增删后重置模型，刷新表格行数
    updateActions();
    updateStatusBar();
}

void MainWindow::onTaskAdded(const QString& id)
{
    if (!m_tray || !QSystemTrayIcon::supportsMessages())
        return;
    const DownloadTask* t = m_mgr->findTask(id);
    if (!t)
        return;
    QString body = t->fileName;
    if (t->size > 0)
        body += QStringLiteral("（%1）").arg(Fmt::size(t->size));
    m_tray->showMessage(QStringLiteral("已添加下载"), body, makeAppIcon(), 4000);
}

void MainWindow::onProgressUpdated()
{
    m_model->onProgressUpdated();
    updateStatusBar();
}

void MainWindow::onSelectionChanged()
{
    updateActions();
}

void MainWindow::onAdd()
{
    AddDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted)
        m_mgr->addRequest(dlg.request());
}

void MainWindow::onPause()
{
    const QString id = selectedTaskId();
    if (!id.isEmpty())
        m_mgr->pauseTask(id);
}

void MainWindow::onResume()
{
    const QString id = selectedTaskId();
    if (!id.isEmpty())
        m_mgr->resumeTask(id);
}

void MainWindow::onRemove()
{
    const QString id = selectedTaskId();
    if (id.isEmpty())
        return;
    const DownloadTask* t = m_mgr->findTask(id);
    if (!t)
        return;
    bool deleteFile = false;
    if (t->status == TaskStatus::Completed) {
        const auto btn = QMessageBox::question(
            this, QStringLiteral("删除任务"),
            QStringLiteral("同时删除已下载的文件吗？\n%1").arg(t->targetPath),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (btn == QMessageBox::Cancel)
            return;
        deleteFile = (btn == QMessageBox::Yes);
    }
    m_mgr->removeTask(id, deleteFile);
}

void MainWindow::onSettings()
{
    SettingsDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        dlg.apply();
        Settings& st = Settings::instance();
        m_mgr->onSettingsChanged();
        m_server->setPanelSettings(st.chromePanel, st.foxPanel, st.edgePanel);
    }
}

void MainWindow::onDoubleClicked(const QModelIndex& index)
{
    const QString id = m_model->taskIdAt(index.row());
    const DownloadTask* t = id.isEmpty() ? nullptr : m_mgr->findTask(id);
    if (!t)
        return;
    if (t->status == TaskStatus::Completed)
        QDesktopServices::openUrl(QUrl::fromLocalFile(t->targetPath));
    else if (t->status == TaskStatus::Paused || t->status == TaskStatus::Error)
        m_mgr->resumeTask(id);
}

void MainWindow::onContextMenu(const QPoint& pos)
{
    const QModelIndex idx = m_table->indexAt(pos);
    if (!idx.isValid())
        return;
    m_table->selectRow(idx.row());
    const QString id = m_model->taskIdAt(idx.row());
    const DownloadTask* t = m_mgr->findTask(id);
    if (!t)
        return;

    QMenu menu(this);
    if (t->status == TaskStatus::Paused || t->status == TaskStatus::Error) {
        QAction* a = menu.addAction(QStringLiteral("继续"));
        connect(a, &QAction::triggered, this, [this, id]() { m_mgr->resumeTask(id); });
    }
    if (t->status == TaskStatus::Queued || t->status == TaskStatus::Probing
        || t->status == TaskStatus::Downloading) {
        QAction* a = menu.addAction(QStringLiteral("暂停"));
        connect(a, &QAction::triggered, this, [this, id]() { m_mgr->pauseTask(id); });
    }
    if (t->status == TaskStatus::Completed) {
        QAction* a = menu.addAction(QStringLiteral("打开文件"));
        connect(a, &QAction::triggered, this, [t]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(t->targetPath));
        });
        QAction* b = menu.addAction(QStringLiteral("打开所在文件夹"));
        connect(b, &QAction::triggered, this, [t]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(t->targetPath).absolutePath()));
        });
    }
    menu.addSeparator();
    QAction* actCopy = menu.addAction(QStringLiteral("复制下载地址"));
    connect(actCopy, &QAction::triggered, this, [t]() {
        QApplication::clipboard()->setText(t->url);
    });
    QAction* actDel = menu.addAction(QStringLiteral("删除任务"));
    connect(actDel, &QAction::triggered, this, &MainWindow::onRemove);
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}
