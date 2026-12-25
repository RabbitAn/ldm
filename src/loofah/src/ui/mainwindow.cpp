#include "mainwindow.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QStackedWidget>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTableView>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QWindow>

#include "adddialog.h"
#include "core/downloadmanager.h"
#include "core/notifier.h"
#include "core/settings.h"
#include "downloadmodel.h"
#include "ext/websocketserver.h"
#include "format.h"
#include "settingsdialog.h"
#include "theme.h"
#include "ui/trayicon.h"

namespace {

constexpr int kRowHeight = 48;

// 表格列布局：左右两侧固定宽度列，文件名与描述列自适应；窗口较窄时隐藏描述列
struct ColRects {
    QRect name;
    QRect size;
    QRect progress;
    QRect speed;
    QRect status;
    QRect desc;
};

ColRects computeColumns(const QRect& r)
{
    const int pad = 12;
    const int gap = 10;
    const int wSize = 78;
    const int wProg = 140;
    const int wSpeed = 88;
    const int wStatus = 72;
    const int wDesc = r.width() < 940 ? 0 : qBound(140, r.width() * 22 / 100, 220);

    int right = r.right() - pad;
    const int top = r.top();
    const int h = r.height();
    ColRects c;
    if (wDesc > 0) {
        c.desc = QRect(right - wDesc + 1, top, wDesc, h);
        right = c.desc.left() - gap;
    }
    c.status = QRect(right - wStatus + 1, top, wStatus, h);
    right = c.status.left() - gap;
    c.speed = QRect(right - wSpeed + 1, top, wSpeed, h);
    right = c.speed.left() - gap;
    c.progress = QRect(right - wProg + 1, top, wProg, h);
    right = c.progress.left() - gap;
    c.size = QRect(right - wSize + 1, top, wSize, h);
    right = c.size.left() - gap;
    const int left = r.left() + pad;
    c.name = QRect(left, top, qMax(60, right - left + 1), h);
    return c;
}

struct StatusStyle {
    QString symbol;
    QString text;
    QColor color;
};

StatusStyle statusStyle(TaskStatus s)
{
    switch (s) {
    case TaskStatus::Queued:
        return {QStringLiteral("·"), QStringLiteral("等待中"), Theme::InkMuted};
    case TaskStatus::Probing:
        return {QStringLiteral("…"), QStringLiteral("获取信息"), Theme::Accent};
    case TaskStatus::Downloading:
        return {QStringLiteral("↓"), QStringLiteral("下载中"), Theme::Accent};
    case TaskStatus::Paused:
        return {QStringLiteral("‖"), QStringLiteral("已暂停"), Theme::InkMuted};
    case TaskStatus::Completed:
        return {QStringLiteral("✓"), QStringLiteral("已完成"), Theme::Success};
    case TaskStatus::Error:
        return {QStringLiteral("!"), QStringLiteral("错误"), Theme::Danger};
    }
    return {QString(), QString(), Theme::InkMuted};
}

QFont uiFont(int pixelSize, QFont::Weight weight = QFont::Normal)
{
    QFont f(Theme::uiFontFamily());
    f.setPixelSize(pixelSize);
    f.setWeight(weight);
    return f;
}

QFont monoFont(int pixelSize, QFont::Weight weight = QFont::Normal)
{
    QFont f(Theme::monoFontFamily());
    f.setPixelSize(pixelSize);
    f.setWeight(weight);
    return f;
}

// 表头：与任务行共用同一套列布局，随表格视口宽度对齐
class HeaderWidget : public QWidget
{
public:
    explicit HeaderWidget(QTableView* table, QWidget* parent = nullptr)
        : QWidget(parent), m_table(table)
    {
        setFixedHeight(26);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), Theme::Window);
        p.fillRect(QRect(0, height() - 1, width(), 1), Theme::Border);
        // 表格隐藏（空状态页）时视口宽度不可靠，直接按表头宽度计算
        int vw = width();
        if (m_table && m_table->isVisible())
            vw = m_table->viewport()->width();
        const ColRects c = computeColumns(QRect(0, 0, vw, height() - 1));
        p.setFont(uiFont(11, QFont::Medium));
        p.setPen(Theme::InkMuted);
        auto draw = [&](const QRect& col, const QString& text, Qt::Alignment al) {
            if (col.isValid())
                p.drawText(col, al | Qt::AlignVCenter, text);
        };
        draw(c.name, QStringLiteral("文件名"), Qt::AlignLeft);
        draw(c.size, QStringLiteral("大小"), Qt::AlignRight);
        draw(c.progress, QStringLiteral("进度"), Qt::AlignLeft);
        draw(c.speed, QStringLiteral("速度"), Qt::AlignRight);
        draw(c.status, QStringLiteral("状态"), Qt::AlignLeft);
        draw(c.desc, QStringLiteral("描述 / 地址"), Qt::AlignLeft);
    }

private:
    QTableView* m_table = nullptr;
};

} // namespace

// 标题栏窗口按钮：最小化 / 最大化 / 还原 / 关闭，全部自绘
class CaptionButton : public QAbstractButton
{
public:
    enum Kind { Minimize, Maximize, Restore, Close };

    explicit CaptionButton(Kind kind, QWidget* parent = nullptr)
        : QAbstractButton(parent), m_kind(kind)
    {
        setFixedSize(44, 34);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::ArrowCursor);
    }

    void setKind(Kind kind)
    {
        if (m_kind == kind)
            return;
        m_kind = kind;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        const bool hover = underMouse();
        const bool down = isDown();
        QColor bg = Theme::Window;
        QColor fg = Theme::Ink;
        if (m_kind == Close) {
            if (down)
                bg = Theme::DangerPressed;
            else if (hover)
                bg = Theme::Danger;
            if (hover || down)
                fg = Theme::Surface;
        } else {
            if (down)
                bg = Theme::CaptionPressed;
            else if (hover)
                bg = Theme::CaptionHover;
        }
        p.fillRect(rect(), bg);

        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(QPen(fg, 1.0));
        p.setBrush(Qt::NoBrush);
        const qreal cx = width() / 2.0;
        const qreal cy = height() / 2.0;
        switch (m_kind) {
        case Minimize:
            p.drawLine(QPointF(cx - 4.5, cy + 0.5), QPointF(cx + 4.5, cy + 0.5));
            break;
        case Maximize:
            p.drawRect(QRectF(cx - 4.5, cy - 4.5, 9, 9));
            break;
        case Restore: {
            // 后方窗口 + 前方窗口（用底色遮住重叠部分）
            const QRectF back(cx - 2.5, cy - 5.5, 8, 8);
            const QRectF front(cx - 5.5, cy - 2.5, 8, 8);
            p.drawRect(back);
            p.fillRect(front.adjusted(1, 1, -1, -1), bg);
            p.drawRect(front);
            break;
        }
        case Close:
            p.drawLine(QPointF(cx - 4.5, cy - 4.5), QPointF(cx + 4.5, cy + 4.5));
            p.drawLine(QPointF(cx + 4.5, cy - 4.5), QPointF(cx - 4.5, cy + 4.5));
            break;
        }
    }

private:
    Kind m_kind;
};

// 自绘标题栏：承载拖动、双击最大化，背景与底部分隔线在此绘制
class TitleBar : public QWidget
{
public:
    explicit TitleBar(MainWindow* win, QWidget* parent = nullptr)
        : QWidget(parent), m_win(win)
    {
        setFixedHeight(34);
        setAttribute(Qt::WA_StyledBackground, true);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), Theme::Window);
        p.fillRect(QRect(0, height() - 1, width(), 1), Theme::Border);
    }

    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(e);
            return;
        }
        QWidget* win = window();
        // 优先交给窗口管理器（Wayland / 支持 EWMH 的 X11 合成器）
        if (QWindow* wh = win->windowHandle()) {
            if (wh->startSystemMove()) {
                e->accept();
                return;
            }
        }
        // 兜底：手动拖动
        if (win->isMaximized()) {
            const qreal ratio = e->globalPos().x() / qreal(qMax(1, win->width()));
            win->showNormal();
            win->move(e->globalPos().x() - int(win->width() * ratio), e->globalPos().y() - 17);
        }
        m_dragging = true;
        m_offset = e->globalPos() - win->pos();
        e->accept();
    }

    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (m_dragging && (e->buttons() & Qt::LeftButton)) {
            window()->move(e->globalPos() - m_offset);
            e->accept();
            return;
        }
        QWidget::mouseMoveEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent* e) override
    {
        m_dragging = false;
        QWidget::mouseReleaseEvent(e);
    }

    void mouseDoubleClickEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton) {
            m_win->toggleMaximize();
            e->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(e);
    }

private:
    MainWindow* m_win = nullptr;
    bool m_dragging = false;
    QPoint m_offset;
};

TaskRowDelegate::TaskRowDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

QSize TaskRowDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    Q_UNUSED(index);
    return QSize(option.rect.width(), kRowHeight);
}

void TaskRowDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                            const QModelIndex& index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setRenderHint(QPainter::TextAntialiasing, true);

    const QRect r = option.rect;
    const bool selected = (option.state & QStyle::State_Selected) != 0;
    const bool hover = (option.state & QStyle::State_MouseOver) != 0;

    // 行底：表面色 / 悬停 / 选中（左侧 2px 强调色条）
    QColor bg = Theme::Surface;
    if (hover)
        bg = Theme::Hover;
    if (selected)
        bg = Theme::SelectedRow;
    painter->fillRect(r, bg);
    if (selected)
        painter->fillRect(QRect(r.left(), r.top(), 2, r.height()), Theme::Accent);
    painter->fillRect(QRect(r.left(), r.bottom(), r.width(), 1), Theme::Divider);

    const auto status = static_cast<TaskStatus>(index.data(DownloadTableModel::StatusRole).toInt());
    const QString hashState = index.data(DownloadTableModel::HashStateRole).toString();
    const bool isHls = index.data(DownloadTableModel::HlsRole).toBool();
    const qint64 size = index.data(DownloadTableModel::SizeRole).toLongLong();
    const qint64 speed = index.data(DownloadTableModel::SpeedRole).toLongLong();
    const int percent = index.data(DownloadTableModel::PercentRole).toInt();
    const QVariantList segProgress = index.data(DownloadTableModel::SegmentProgressRole).toList();
    const QString name = index.data(Qt::DisplayRole).toString();
    const QString url = index.data(DownloadTableModel::UrlRole).toString();
    const QString desc =
        index.sibling(index.row(), DownloadTableModel::ColDesc).data(Qt::DisplayRole).toString();
    const QString errText = index.data(DownloadTableModel::ErrorTextRole).toString();
    const QString sizeText =
        index.sibling(index.row(), DownloadTableModel::ColSize).data(Qt::DisplayRole).toString();

    const ColRects c = computeColumns(r);

    // 文件名 + HLS 描边标记
    {
        const QFont nf = uiFont(12);
        const QFontMetrics fm(nf);
        const QFont tf = monoFont(10);
        const QFontMetrics tfm(tf);
        const QString tag = QStringLiteral("[HLS]");
        const int tagW = tfm.horizontalAdvance(tag) + 6;
        const int nameW = qMax(30, c.name.width() - (isHls ? tagW : 0));
        const QString elided = fm.elidedText(name, Qt::ElideMiddle, nameW);
        painter->setFont(nf);
        painter->setPen(Theme::Ink);
        painter->drawText(c.name, Qt::AlignLeft | Qt::AlignVCenter, elided);
        if (isHls) {
            const int nx = c.name.left() + fm.horizontalAdvance(elided) + 6;
            painter->setFont(tf);
            painter->setPen(Theme::InkMuted);
            painter->drawText(QRect(nx, c.name.top(), tagW, c.name.height()),
                              Qt::AlignLeft | Qt::AlignVCenter, tag);
        }
    }

    // 大小
    {
        QString text;
        if (isHls)
            text = sizeText == QLatin1String("-") ? QStringLiteral("—") : sizeText;
        else
            text = size >= 0 ? Fmt::size(size) : QStringLiteral("—");
        const bool unknown = (text == QStringLiteral("—"));
        painter->setFont(monoFont(12));
        painter->setPen(unknown ? Theme::InkMuted : Theme::Ink);
        painter->drawText(c.size, Qt::AlignRight | Qt::AlignVCenter, text);
    }

    // 进度：多连接任务逐连接显示细条（最多 8 条）；HLS 与单连接任务保持整体分段条
    {
        const int segW = 7;
        const int gap = 2;
        const int barW = 10 * segW + 9 * gap; // 88
        const int bx = c.progress.left();

        QColor fill = Theme::InkMuted;
        if (status == TaskStatus::Downloading || status == TaskStatus::Probing)
            fill = Theme::Accent;
        else if (status == TaskStatus::Completed)
            fill = Theme::Success;
        else if (status == TaskStatus::Error)
            fill = Theme::Danger;

        if (!isHls && segProgress.size() > 1) {
            // 分段数超过 8 时按连续分段合并为 8 条，保持总进度比例
            const int n = segProgress.size();
            const int bars = qMin(8, n);
            const int barH = 3;
            const int barGap = 2;
            const int totalH = bars * barH + (bars - 1) * barGap;
            int y = c.progress.top() + (c.progress.height() - totalH) / 2;
            for (int i = 0; i < bars; ++i) {
                const int from = i * n / bars;
                const int to = (i + 1) * n / bars;
                qreal sum = 0.0;
                for (int j = from; j < to; ++j)
                    sum += segProgress.at(j).toReal();
                const qreal f = to > from ? qBound<qreal>(0.0, sum / (to - from), 1.0) : 0.0;
                const QRect bar(bx, y, barW, barH);
                painter->fillRect(bar, Theme::Track);
                if (f > 0) {
                    const int fw = qMax(1, static_cast<int>(barW * f + 0.5));
                    painter->fillRect(QRect(bar.left(), bar.top(), fw, bar.height()), fill);
                }
                y += barH + barGap;
            }
        } else {
            const int barH = 6;
            const int by = c.progress.top() + (c.progress.height() - barH) / 2;
            const qreal frac = percent >= 0 ? qBound(0, percent, 100) / 100.0 : 0.0;
            for (int i = 0; i < 10; ++i) {
                const QRect seg(bx + i * (segW + gap), by, segW, barH);
                painter->fillRect(seg, Theme::Track);
                const qreal f = qBound<qreal>(0.0, frac * 10.0 - i, 1.0);
                if (f > 0) {
                    const int fw = qMax(1, static_cast<int>(segW * f + 0.5));
                    painter->fillRect(QRect(seg.left(), seg.top(), fw, seg.height()), fill);
                }
            }
        }

        const QRect pctRect(bx + barW + 8, c.progress.top(), c.progress.width() - barW - 8,
                            c.progress.height());
        painter->setFont(monoFont(12));
        painter->setPen(percent >= 0 ? Theme::Ink : Theme::InkMuted);
        painter->drawText(pctRect, Qt::AlignRight | Qt::AlignVCenter,
                          percent >= 0 ? QStringLiteral("%1%").arg(percent) : QStringLiteral("—"));
    }

    // 速度：仅下载中显示，其余为占位破折号
    {
        painter->setFont(monoFont(12));
        if (status == TaskStatus::Downloading) {
            const QString sp = speed > 0 ? Fmt::speed(speed) : QStringLiteral("连接中");
            painter->setPen(speed > 0 ? Theme::Accent : Theme::InkMuted);
            painter->drawText(c.speed, Qt::AlignRight | Qt::AlignVCenter, sp);
        } else {
            painter->setPen(Theme::InkMuted);
            painter->drawText(c.speed, Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("—"));
        }
    }

    // 状态：符号 + 文字
    {
        // 下载已完成但后台仍在计算哈希时显示「校验中」
        const bool verifying =
            status == TaskStatus::Completed && hashState == QLatin1String("computing");
        const StatusStyle st =
            verifying ? StatusStyle{QStringLiteral("…"), QStringLiteral("校验中"), Theme::Accent}
                      : statusStyle(status);
        const QFont f = uiFont(11, QFont::Medium);
        const QFontMetrics fm(f);
        painter->setFont(f);
        painter->setPen(st.color);
        const int symW = fm.horizontalAdvance(st.symbol);
        painter->drawText(QRect(c.status.left(), c.status.top(), symW + 2, c.status.height()),
                          Qt::AlignLeft | Qt::AlignVCenter, st.symbol);
        painter->drawText(QRect(c.status.left() + symW + 5, c.status.top(),
                                c.status.width() - symW - 5, c.status.height()),
                          Qt::AlignLeft | Qt::AlignVCenter, st.text);
    }

    // 描述 / 地址（出错时显示错误信息）
    if (c.desc.isValid()) {
        QString text = desc.isEmpty() ? url : desc;
        QColor color = Theme::InkMuted;
        if (status == TaskStatus::Error && !errText.isEmpty()) {
            text = errText;
            color = Theme::Danger;
        }
        const QFont f = uiFont(12);
        const QFontMetrics fm(f);
        painter->setFont(f);
        painter->setPen(color);
        painter->drawText(c.desc, Qt::AlignLeft | Qt::AlignVCenter,
                          fm.elidedText(text, Qt::ElideRight, c.desc.width()));
    }

    painter->restore();
}

MainWindow::MainWindow(DownloadManager* mgr, ExtensionServer* server, QWidget* parent)
    : QMainWindow(parent), m_mgr(mgr), m_server(server)
{
    setWindowTitle(QStringLiteral("Loofah"));
    setWindowIcon(makeTrayIcon());
    // 去掉系统窗口外框，标题栏、窗口按钮、边缘缩放全部自绘/自管
    setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    resize(1040, 700);
    setMinimumSize(820, 540);

    QWidget* central = new QWidget(this);
    central->setObjectName(QStringLiteral("centralRoot"));
    QVBoxLayout* root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 自绘标题栏：应用图标 + 标题 + 菜单 + 窗口按钮
    m_titleBar = new TitleBar(this, central);
    QHBoxLayout* titleLay = new QHBoxLayout(m_titleBar);
    titleLay->setContentsMargins(10, 0, 0, 0);
    titleLay->setSpacing(0);

    QLabel* titleIcon = new QLabel(m_titleBar);
    titleIcon->setPixmap(windowIcon().pixmap(16, 16));
    titleIcon->setFixedSize(16, 16);
    titleLay->addWidget(titleIcon, 0, Qt::AlignVCenter);
    titleLay->addSpacing(6);
    QLabel* titleText = new QLabel(QStringLiteral("Loofah"), m_titleBar);
    titleText->setObjectName(QStringLiteral("titleBarTitle"));
    titleLay->addWidget(titleText, 0, Qt::AlignVCenter);
    titleLay->addSpacing(10);

    QMenuBar* mb = new QMenuBar(m_titleBar);
    mb->setNativeMenuBar(false);
    titleLay->addWidget(mb, 0, Qt::AlignVCenter);
    titleLay->addStretch(1);

    m_btnMin = new CaptionButton(CaptionButton::Minimize, m_titleBar);
    m_btnMax = new CaptionButton(CaptionButton::Maximize, m_titleBar);
    m_btnClose = new CaptionButton(CaptionButton::Close, m_titleBar);
    m_btnMin->setToolTip(QStringLiteral("最小化"));
    m_btnMax->setToolTip(QStringLiteral("最大化"));
    m_btnClose->setToolTip(QStringLiteral("关闭"));
    connect(m_btnMin, &QAbstractButton::clicked, this, &QWidget::showMinimized);
    connect(m_btnMax, &QAbstractButton::clicked, this, &MainWindow::toggleMaximize);
    connect(m_btnClose, &QAbstractButton::clicked, this, &QWidget::close);
    titleLay->addWidget(m_btnMin);
    titleLay->addWidget(m_btnMax);
    titleLay->addWidget(m_btnClose);
    root->addWidget(m_titleBar);

    // 菜单
    QMenu* fileMenu = mb->addMenu(QStringLiteral("文件(&F)"));
    m_actAdd = fileMenu->addAction(QStringLiteral("新建下载(&N)…"));
    m_actAdd->setShortcut(QKeySequence(QStringLiteral("Ctrl+N")));
    connect(m_actAdd, &QAction::triggered, this, &MainWindow::onAdd);
    QAction* actSettingsMenu = fileMenu->addAction(QStringLiteral("设置(&S)…"));
    connect(actSettingsMenu, &QAction::triggered, this, &MainWindow::onSettings);
    fileMenu->addSeparator();
    QAction* actQuitMenu = fileMenu->addAction(QStringLiteral("退出(&Q)"));
    actQuitMenu->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
    connect(actQuitMenu, &QAction::triggered, this, [this]() {
        m_quitting = true;
        qApp->quit();
    });

    QMenu* taskMenu = mb->addMenu(QStringLiteral("任务(&T)"));
    m_actResume = taskMenu->addAction(QStringLiteral("继续"));
    connect(m_actResume, &QAction::triggered, this, &MainWindow::onResume);
    m_actPause = taskMenu->addAction(QStringLiteral("暂停"));
    connect(m_actPause, &QAction::triggered, this, &MainWindow::onPause);
    m_actRemove = taskMenu->addAction(QStringLiteral("删除"));
    connect(m_actRemove, &QAction::triggered, this, &MainWindow::onRemove);
    taskMenu->addSeparator();
    m_actSelectAll = taskMenu->addAction(QStringLiteral("全选"));
    m_actSelectAll->setShortcut(QKeySequence(QStringLiteral("Ctrl+A")));
    connect(m_actSelectAll, &QAction::triggered, this, [this]() { m_table->selectAll(); });

    QMenu* helpMenu = mb->addMenu(QStringLiteral("帮助(&H)"));
    QAction* actAbout = helpMenu->addAction(QStringLiteral("关于"));
    connect(actAbout, &QAction::triggered, this, [this]() {
        QMessageBox::about(
            this, QStringLiteral("关于"),
            QStringLiteral("<b>Loofah</b><br>"
                           "兼容 NDM 浏览器扩展（neatextension.v1 协议）的跨平台下载器<br><br>"
                           "监听：127.0.0.1:10007/download<br>"
                           "在 Chrome / Firefox 中安装官方 NeatDownloadManager 扩展或随附的 Loofah 扩展即可接管下载。"));
    });

    // 工具栏
    QWidget* toolBar = new QWidget(central);
    toolBar->setObjectName(QStringLiteral("toolBar"));
    toolBar->setAttribute(Qt::WA_StyledBackground, true);
    QHBoxLayout* toolLay = new QHBoxLayout(toolBar);
    toolLay->setContentsMargins(12, 8, 12, 8);
    toolLay->setSpacing(6);

    m_btnAdd = new QPushButton(QStringLiteral("新建下载"), toolBar);
    m_btnAdd->setObjectName(QStringLiteral("primaryButton"));
    m_btnAdd->setIcon(QIcon(QStringLiteral(":/icons/plus.svg")));
    m_btnAdd->setIconSize(QSize(12, 12));
    m_btnAdd->setFixedHeight(28);
    m_btnAdd->setCursor(Qt::PointingHandCursor);
    connect(m_btnAdd, &QPushButton::clicked, this, &MainWindow::onAdd);
    toolLay->addWidget(m_btnAdd);

    toolLay->addSpacing(4);
    QFrame* div1 = new QFrame(toolBar);
    div1->setObjectName(QStringLiteral("vDivider"));
    div1->setFixedSize(1, 18);
    toolLay->addWidget(div1);
    toolLay->addSpacing(4);

    m_btnResume = new QPushButton(QStringLiteral("继续"), toolBar);
    m_btnResume->setFixedHeight(28);
    m_btnResume->setCursor(Qt::PointingHandCursor);
    connect(m_btnResume, &QPushButton::clicked, this, &MainWindow::onResume);
    toolLay->addWidget(m_btnResume);

    m_btnPause = new QPushButton(QStringLiteral("暂停"), toolBar);
    m_btnPause->setFixedHeight(28);
    m_btnPause->setCursor(Qt::PointingHandCursor);
    connect(m_btnPause, &QPushButton::clicked, this, &MainWindow::onPause);
    toolLay->addWidget(m_btnPause);

    m_btnRemove = new QPushButton(QStringLiteral("删除"), toolBar);
    m_btnRemove->setFixedHeight(28);
    m_btnRemove->setCursor(Qt::PointingHandCursor);
    connect(m_btnRemove, &QPushButton::clicked, this, &MainWindow::onRemove);
    toolLay->addWidget(m_btnRemove);

    toolLay->addStretch(1);

    m_btnSettings = new QPushButton(QStringLiteral("设置"), toolBar);
    m_btnSettings->setObjectName(QStringLiteral("ghostButton"));
    refreshThemeIcons();
    m_btnSettings->setIconSize(QSize(14, 14));
    m_btnSettings->setFixedHeight(28);
    m_btnSettings->setCursor(Qt::PointingHandCursor);
    connect(m_btnSettings, &QPushButton::clicked, this, &MainWindow::onSettings);
    toolLay->addWidget(m_btnSettings);

    root->addWidget(toolBar);

    // 任务表格：单列铺满，由委托按真实列绘制整行
    m_model = new DownloadTableModel(m_mgr, this);
    m_table = new QTableView(central);
    m_table->setModel(m_model);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setShowGrid(false);
    m_table->setAlternatingRowColors(false);
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_table->setMouseTracking(true);
    m_table->viewport()->setAttribute(Qt::WA_Hover, true);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(kRowHeight);
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->verticalHeader()->setMinimumSectionSize(kRowHeight);
    m_table->horizontalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(DownloadTableModel::ColName,
                                                      QHeaderView::Stretch);
    for (int c = 1; c < DownloadTableModel::ColCount; ++c)
        m_table->setColumnHidden(c, true);
    m_table->setItemDelegate(new TaskRowDelegate(m_table));
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table, &QTableView::customContextMenuRequested, this, &MainWindow::onContextMenu);
    connect(m_table, &QTableView::doubleClicked, this, &MainWindow::onDoubleClicked);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &MainWindow::onSelectionChanged);
    // 选中任务后按 Delete 删除（与工具栏/右键菜单一致）
    auto* delShortcut = new QShortcut(QKeySequence::Delete, m_table);
    delShortcut->setContext(Qt::WidgetShortcut);
    connect(delShortcut, &QShortcut::activated, this, &MainWindow::onRemove);

    HeaderWidget* header = new HeaderWidget(m_table, central);
    root->addWidget(header);
    // 滚动条出现/消失会改变视口宽度，表头随之重绘保持列对齐
    connect(m_table->verticalScrollBar(), &QScrollBar::rangeChanged, header,
            [header](int, int) { header->update(); });

    // 空状态页：保留表头，列表区居中提示与主按钮
    m_emptyPage = new QWidget(this);
    m_emptyPage->setObjectName(QStringLiteral("emptyPage"));
    m_emptyPage->setAttribute(Qt::WA_StyledBackground, true);
    QVBoxLayout* emptyLay = new QVBoxLayout(m_emptyPage);
    emptyLay->setContentsMargins(24, 24, 24, 24);
    emptyLay->setSpacing(6);
    emptyLay->addStretch(1);
    QLabel* emptyTitle = new QLabel(QStringLiteral("还没有下载任务"), m_emptyPage);
    emptyTitle->setObjectName(QStringLiteral("emptyTitle"));
    emptyTitle->setAlignment(Qt::AlignCenter);
    QLabel* emptyDesc = new QLabel(
        QStringLiteral("在浏览器里点击下载链接会自动出现在这里，也可以手动添加下载地址。"), m_emptyPage);
    emptyDesc->setObjectName(QStringLiteral("emptyDesc"));
    emptyDesc->setAlignment(Qt::AlignCenter);
    emptyDesc->setWordWrap(true);
    QPushButton* emptyBtn = new QPushButton(QStringLiteral("新建下载"), m_emptyPage);
    emptyBtn->setObjectName(QStringLiteral("primaryButton"));
    emptyBtn->setIcon(QIcon(QStringLiteral(":/icons/plus.svg")));
    emptyBtn->setIconSize(QSize(12, 12));
    emptyBtn->setFixedHeight(28);
    emptyBtn->setCursor(Qt::PointingHandCursor);
    connect(emptyBtn, &QPushButton::clicked, this, &MainWindow::onAdd);
    emptyLay->addWidget(emptyTitle);
    emptyLay->addWidget(emptyDesc);
    emptyLay->addSpacing(8);
    emptyLay->addWidget(emptyBtn, 0, Qt::AlignHCenter);
    emptyLay->addStretch(1);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(m_table);
    m_stack->addWidget(m_emptyPage);
    // 切换空状态 / 表格页后表头宽度基准变化，重绘保持列对齐
    connect(m_stack, &QStackedWidget::currentChanged, header, [header](int) {
        header->update();
        QTimer::singleShot(0, header, [header]() { header->update(); });
    });
    root->addWidget(m_stack, 1);

    // 底部状态栏：活动统计 / 总速度 / 扩展服务连接状态
    QWidget* statusBar = new QWidget(central);
    statusBar->setObjectName(QStringLiteral("statusBar"));
    statusBar->setAttribute(Qt::WA_StyledBackground, true);
    statusBar->setFixedHeight(26);
    QHBoxLayout* stLay = new QHBoxLayout(statusBar);
    stLay->setContentsMargins(12, 0, 12, 0);
    stLay->setSpacing(8);
    m_lblStatusLeft = new QLabel(statusBar);
    m_lblStatusLeft->setObjectName(QStringLiteral("statusText"));
    stLay->addWidget(m_lblStatusLeft);
    stLay->addStretch(1);
    m_lblSpeed = new QLabel(statusBar);
    m_lblSpeed->setObjectName(QStringLiteral("statusSpeed"));
    stLay->addWidget(m_lblSpeed);
    QFrame* div2 = new QFrame(statusBar);
    div2->setObjectName(QStringLiteral("vDivider"));
    div2->setFixedSize(1, 12);
    stLay->addWidget(div2);
    m_dotPort = new QLabel(statusBar);
    m_dotPort->setObjectName(QStringLiteral("statusDotOn"));
    m_dotPort->setFixedSize(6, 6);
    stLay->addWidget(m_dotPort);
    m_lblPort = new QLabel(statusBar);
    m_lblPort->setObjectName(QStringLiteral("statusText"));
    stLay->addWidget(m_lblPort);
    root->addWidget(statusBar);

    setCentralWidget(central);

    connect(m_mgr, &DownloadManager::tasksChanged, this, &MainWindow::onTasksChanged);
    connect(m_mgr, &DownloadManager::taskAdded, this, &MainWindow::onTaskAdded);
    connect(m_mgr, &DownloadManager::progressUpdated, this, &MainWindow::onProgressUpdated);
    connect(m_mgr, &DownloadManager::taskFinished, this, [this](const QString& id, bool ok) {
        const DownloadTask* t = m_mgr->findTask(id);
        if (!ok) {
            // 校验失败：单独弹出通知（标题、文件名与错误原因）
            if (t && t->hashState == QLatin1String("mismatch")) {
                const QString title = QStringLiteral("校验失败");
                QString body;
                if (!t->description.isEmpty())
                    body += t->description + QStringLiteral("\n");
                body += t->fileName;
                if (!t->errorText.isEmpty())
                    body += QStringLiteral("\n") + t->errorText;
                if (!Notifier::notify(title, body, 6000)) {
                    if (m_tray && QSystemTrayIcon::supportsMessages())
                        m_tray->showMessage(title, body, makeTrayIcon(), 6000);
                }
            }
            return;
        }
        // 完成后托盘图标闪现绿色 3 秒
        m_trayFlashUntil = QDateTime::currentMSecsSinceEpoch() + 3000;
        if (m_trayFlashTimer)
            m_trayFlashTimer->start();
        updateTrayIcon();
        if (!t)
            return;
        QString body = QStringLiteral("%1\n%2").arg(t->fileName, t->targetPath);
        if (t->hashState == QLatin1String("verified"))
            body += QStringLiteral("\n校验通过（%1）").arg(t->hashAlgorithm);
        else if (t->hashState == QLatin1String("computed"))
            body += QStringLiteral("\nMD5 / SHA-256 已计算");
        if (!Notifier::notify(QStringLiteral("下载完成"), body, 6000)) {
            if (m_tray && QSystemTrayIcon::supportsMessages())
                m_tray->showMessage(QStringLiteral("下载完成"), body, makeTrayIcon(), 6000);
        }
        if (Settings::instance().completionDialog) {
            QMessageBox::information(this, QStringLiteral("下载完成"),
                                     QStringLiteral("已完成：%1\n%2").arg(t->fileName, t->targetPath));
        }
    });
    connect(m_server, &ExtensionServer::clientCountChanged, this, &MainWindow::updateStatusBar);

    // 完成闪现到期后恢复常规状态
    m_trayFlashTimer = new QTimer(this);
    m_trayFlashTimer->setSingleShot(true);
    m_trayFlashTimer->setInterval(3000);
    connect(m_trayFlashTimer, &QTimer::timeout, this, [this]() {
        // 粗精度定时器可能提前触发：到期时直接清除截止时间，避免闪现状态卡住
        m_trayFlashUntil = 0;
        updateTrayIcon();
    });

    setupTray();
    updateActions();
    updateStatusBar();
    refreshThemeIcons();
    // 全局事件过滤：捕获窗口边缘按下，交给窗口管理器或手动缩放
    qApp->installEventFilter(this);
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
}

Qt::Edges MainWindow::edgesAt(const QPoint& globalPos) const
{
    const QPoint p = mapFromGlobal(globalPos);
    if (!rect().contains(p))
        return Qt::Edges();
    const int m = 5;
    Qt::Edges edges;
    if (p.x() < m)
        edges |= Qt::LeftEdge;
    if (p.x() >= width() - m)
        edges |= Qt::RightEdge;
    if (p.y() < m)
        edges |= Qt::TopEdge;
    if (p.y() >= height() - m)
        edges |= Qt::BottomEdge;
    return edges;
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        auto* w = qobject_cast<QWidget*>(watched);
        auto* me = static_cast<QMouseEvent*>(event);
        const bool captionOrMenu = (w && w->parentWidget() == m_titleBar
                                    && qobject_cast<QAbstractButton*>(w) != nullptr)
                                   || qobject_cast<QMenuBar*>(w) != nullptr
                                   || qobject_cast<QScrollBar*>(w) != nullptr;
        if (w && me->button() == Qt::LeftButton && w->window() == this && !isMaximized()
            && !captionOrMenu) {
            const Qt::Edges edges = edgesAt(me->globalPos());
            if (edges) {
                if (QWindow* wh = windowHandle()) {
                    if (wh->startSystemResize(edges))
                        return true;
                }
                // 兜底：窗口管理器不支持系统缩放时手动调整几何
                m_resizing = true;
                m_resizeEdges = edges;
                m_resizeStartGeom = geometry();
                m_resizeStartGlobal = me->globalPos();
                grabMouse();
                return true;
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (m_resizing) {
        const QPoint d = event->globalPos() - m_resizeStartGlobal;
        QRect g = m_resizeStartGeom;
        const int minW = minimumWidth();
        const int minH = minimumHeight();
        if (m_resizeEdges & Qt::LeftEdge)
            g.setLeft(qMin(g.right() - minW + 1, g.left() + d.x()));
        if (m_resizeEdges & Qt::RightEdge)
            g.setRight(qMax(g.left() + minW - 1, g.right() + d.x()));
        if (m_resizeEdges & Qt::TopEdge)
            g.setTop(qMin(g.bottom() - minH + 1, g.top() + d.y()));
        if (m_resizeEdges & Qt::BottomEdge)
            g.setBottom(qMax(g.top() + minH - 1, g.bottom() + d.y()));
        setGeometry(g);
        event->accept();
        return;
    }
    QMainWindow::mouseMoveEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_resizing) {
        m_resizing = false;
        releaseMouse();
        event->accept();
        return;
    }
    QMainWindow::mouseReleaseEvent(event);
}

void MainWindow::paintEvent(QPaintEvent* event)
{
    QMainWindow::paintEvent(event);
    // 无系统外框时自绘 1px 窗口描边
    QPainter p(this);
    p.setPen(Theme::Border);
    p.setBrush(Qt::NoBrush);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && m_btnMax) {
        m_btnMax->setKind(isMaximized() ? CaptionButton::Restore : CaptionButton::Maximize);
    } else if (event->type() == QEvent::StyleChange
               || event->type() == QEvent::PaletteChange
               || event->type() == QEvent::ApplicationPaletteChange) {
        // 深浅主题切换后同步工具按钮的深色图标变体
        refreshThemeIcons();
    }
}

void MainWindow::refreshThemeIcons()
{
    if (!m_btnSettings)
        return;
    const QString path = Theme::isDark() ? QStringLiteral(":/icons/settings_dark.svg")
                                         : QStringLiteral(":/icons/settings.svg");
    if (m_btnSettings->property("themeIconPath").toString() == path)
        return;
    m_btnSettings->setProperty("themeIconPath", path);
    m_btnSettings->setIcon(QIcon(path));
}

void MainWindow::toggleMaximize()
{
    if (isMaximized())
        showNormal();
    else
        showMaximized();
}

void MainWindow::showFromSecondInstance()
{
    if (isMinimized())
        showNormal();
    else
        show();
    raise();
    activateWindow();
}

void MainWindow::onThemeChanged()
{
    refreshThemeIcons();
    updateTrayIcon();
    update();
}

void MainWindow::setupTray()
{
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return;
    m_tray = new QSystemTrayIcon(makeTrayIcon(), this);
    QMenu* menu = new QMenu(this);
#if !defined(Q_OS_LINUX)
    // 菜单顶部标题：应用图标 + 名称，不响应鼠标（Linux 托盘菜单首项显示为空白，跳过）
    QWidgetAction* headerAction = new QWidgetAction(menu);
    QWidget* header = new QWidget(menu);
    header->setAttribute(Qt::WA_TransparentForMouseEvents);
    QHBoxLayout* headerLay = new QHBoxLayout(header);
    headerLay->setContentsMargins(10, 6, 10, 6);
    headerLay->setSpacing(8);
    QLabel* headerIcon = new QLabel(header);
    headerIcon->setPixmap(makeTrayIcon().pixmap(16, 16));
    headerIcon->setFixedSize(16, 16);
    headerIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    headerLay->addWidget(headerIcon);
    QLabel* headerTitle = new QLabel(QStringLiteral("Loofah"), header);
    headerTitle->setObjectName(QStringLiteral("trayMenuHeaderTitle"));
    headerTitle->setAttribute(Qt::WA_TransparentForMouseEvents);
    headerLay->addWidget(headerTitle);
    headerLay->addStretch(1);
    headerAction->setDefaultWidget(header);
    menu->addAction(headerAction);
    menu->addSeparator();
#endif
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
    // 下载中托盘图标动效：150ms 逐帧刷新，由 updateTrayIcon 控制启停
    m_trayTimer = new QTimer(this);
    m_trayTimer->setInterval(150);
    connect(m_trayTimer, &QTimer::timeout, this, [this]() {
        m_trayFrame = (m_trayFrame + 1) % 8;
        updateTrayIcon();
    });
    m_tray->show();
    updateTrayIcon();
}

void MainWindow::updateTrayIcon()
{
    if (!m_tray || !m_trayTimer)
        return;
    int active = 0;
    bool hasError = false;
    bool hasPaused = false;
    const QList<DownloadTask>& tasks = m_mgr->tasks();
    for (const DownloadTask& t : tasks) {
        switch (t.status) {
        case TaskStatus::Probing:
        case TaskStatus::Downloading:
            ++active;
            break;
        case TaskStatus::Error:
            hasError = true;
            break;
        case TaskStatus::Paused:
            hasPaused = true;
            break;
        case TaskStatus::Queued:
        case TaskStatus::Completed:
            break;
        }
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool flash = m_trayFlashUntil > now;
    const TrayState state = trayStateFor(active > 0, flash, hasError, hasPaused);
    const QString tip = trayTooltip(active > 0, active);
    if (tip != m_trayTooltip) {
        m_trayTooltip = tip;
        m_tray->setToolTip(tip);
    }

    if (state == TrayState::Active) {
        if (!m_trayTimer->isActive()) {
            m_trayFrame = 0;
            m_trayTimer->start();
        }
    } else {
        if (m_trayTimer->isActive())
            m_trayTimer->stop();
        m_trayFrame = 0;
    }
    const int phase = state == TrayState::Active ? m_trayFrame : -1;
    const int key = static_cast<int>(state) * 16 + (phase + 1);
    if (key != m_trayIconKey) {
        m_trayIconKey = key;
        m_tray->setIcon(makeTrayIcon(phase, state));
    }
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

QStringList MainWindow::selectedTaskIds() const
{
    QStringList ids;
    if (!m_table->selectionModel())
        return ids;
    const QModelIndexList rows = m_table->selectionModel()->selectedRows(0);
    for (const QModelIndex& idx : rows) {
        const QString id = m_model->taskIdAt(idx.row());
        if (!id.isEmpty())
            ids.append(id);
    }
    return ids;
}

void MainWindow::updateActions()
{
    bool canPause = false;
    bool canResume = false;
    const QStringList ids = selectedTaskIds();
    for (const QString& id : ids) {
        const DownloadTask* t = m_mgr->findTask(id);
        if (!t)
            continue;
        if (t->status == TaskStatus::Queued || t->status == TaskStatus::Probing
            || t->status == TaskStatus::Downloading)
            canPause = true;
        if (t->status == TaskStatus::Paused || t->status == TaskStatus::Error)
            canResume = true;
    }
    const bool canRemove = !ids.isEmpty();
    m_btnPause->setEnabled(canPause);
    m_btnResume->setEnabled(canResume);
    m_btnRemove->setEnabled(canRemove);
    m_actPause->setEnabled(canPause);
    m_actResume->setEnabled(canResume);
    m_actRemove->setEnabled(canRemove);
}

void MainWindow::updateStatusBar()
{
    const QList<DownloadTask>& tasks = m_mgr->tasks();
    m_lblStatusLeft->setText(QStringLiteral("%1 个活动 · 共 %2 个任务")
                                 .arg(m_mgr->activeCount())
                                 .arg(tasks.size()));
    const qint64 speed = m_mgr->totalSpeed();
    m_lblSpeed->setText(QStringLiteral("总速度 %1")
                            .arg(speed > 0 ? Fmt::speed(speed) : QStringLiteral("0 B/s")));

    const bool on = m_server->isListening();
    const QString dotName = on ? QStringLiteral("statusDotOn") : QStringLiteral("statusDotOff");
    if (m_dotPort->objectName() != dotName) {
        m_dotPort->setObjectName(dotName);
        m_dotPort->style()->unpolish(m_dotPort);
        m_dotPort->style()->polish(m_dotPort);
    }
    if (on) {
        QString text = QStringLiteral("扩展服务 127.0.0.1:%1").arg(m_server->port());
        if (m_server->clientCount() > 0)
            text += QStringLiteral(" · %1 个浏览器").arg(m_server->clientCount());
        m_lblPort->setText(text);
    } else {
        m_lblPort->setText(QStringLiteral("扩展服务未监听 · 端口 10007 被占用"));
    }
    m_stack->setCurrentIndex(tasks.isEmpty() ? 1 : 0);
    updateTrayIcon();
}

void MainWindow::onTasksChanged()
{
    m_model->onTasksChanged(); // 任务列表增删后重置模型，刷新表格行数
    updateActions();
    updateStatusBar();
}

void MainWindow::onTaskAdded(const QString& id)
{
    const DownloadTask* t = m_mgr->findTask(id);
    if (!t)
        return;
    QString body = t->fileName;
    if (t->size > 0)
        body += QStringLiteral("（%1）").arg(Fmt::size(t->size));
    body += QStringLiteral("\n已开始下载");
    if (Notifier::notify(QStringLiteral("已添加下载"), body, 4000))
        return;
    if (!m_tray || !QSystemTrayIcon::supportsMessages())
        return;
    m_tray->showMessage(QStringLiteral("已添加下载"), body, makeTrayIcon(), 4000);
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
    const QStringList ids = selectedTaskIds();
    for (const QString& id : ids)
        m_mgr->pauseTask(id);
}

void MainWindow::onResume()
{
    const QStringList ids = selectedTaskIds();
    for (const QString& id : ids)
        m_mgr->resumeTask(id);
}

void MainWindow::onRemove()
{
    const QStringList ids = selectedTaskIds();
    if (ids.isEmpty())
        return;
    QStringList completedPaths;
    for (const QString& id : ids) {
        const DownloadTask* t = m_mgr->findTask(id);
        // 校验失败的文件仍保留在磁盘上，删除时同样询问并一并删除
        if (t && (t->status == TaskStatus::Completed || t->hashState == QLatin1String("mismatch")))
            completedPaths.append(t->targetPath);
    }
    bool deleteFile = false;
    if (!completedPaths.isEmpty()) {
        QString detail;
        if (ids.size() == 1) {
            detail = completedPaths.first();
        } else {
            detail = QStringLiteral("所选 %1 项中有 %2 个已完成或校验失败的任务，将删除对应文件：")
                         .arg(ids.size())
                         .arg(completedPaths.size());
            const int shown = qMin(completedPaths.size(), 6);
            for (int i = 0; i < shown; ++i)
                detail += QStringLiteral("\n%1").arg(completedPaths.at(i));
            if (completedPaths.size() > shown)
                detail += QStringLiteral("\n…");
        }
        const auto btn = QMessageBox::question(
            this, ids.size() == 1 ? QStringLiteral("删除任务") : QStringLiteral("删除所选任务"),
            QStringLiteral("同时删除已下载的文件吗？\n%1").arg(detail),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (btn == QMessageBox::Cancel)
            return;
        deleteFile = (btn == QMessageBox::Yes);
    }
    for (const QString& id : ids)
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
        updateStatusBar();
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
    // 右键点在已选中的行上时保留多选，否则切换为单选该行
    if (!m_table->selectionModel()->isRowSelected(idx.row(), QModelIndex()))
        m_table->selectRow(idx.row());
    const QString id = m_model->taskIdAt(idx.row());
    const DownloadTask* t = m_mgr->findTask(id);
    if (!t)
        return;

    const QStringList sel = selectedTaskIds();
    if (sel.size() > 1) {
        QMenu menu(this);
        bool canPause = false;
        bool canResume = false;
        for (const QString& sid : sel) {
            const DownloadTask* st = m_mgr->findTask(sid);
            if (!st)
                continue;
            if (st->status == TaskStatus::Queued || st->status == TaskStatus::Probing
                || st->status == TaskStatus::Downloading)
                canPause = true;
            if (st->status == TaskStatus::Paused || st->status == TaskStatus::Error)
                canResume = true;
        }
        if (canResume) {
            QAction* a = menu.addAction(QStringLiteral("继续所选 %1 项").arg(sel.size()));
            connect(a, &QAction::triggered, this, &MainWindow::onResume);
        }
        if (canPause) {
            QAction* a = menu.addAction(QStringLiteral("暂停所选 %1 项").arg(sel.size()));
            connect(a, &QAction::triggered, this, &MainWindow::onPause);
        }
        if (canResume || canPause)
            menu.addSeparator();
        QAction* actDel = menu.addAction(QStringLiteral("删除所选 %1 项").arg(sel.size()));
        connect(actDel, &QAction::triggered, this, &MainWindow::onRemove);
        menu.exec(m_table->viewport()->mapToGlobal(pos));
        return;
    }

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
    const bool mismatch = t->hashState == QLatin1String("mismatch");
    if (t->status == TaskStatus::Completed || mismatch) {
        const QString targetPath = t->targetPath;
        QAction* a = menu.addAction(QStringLiteral("打开文件"));
        connect(a, &QAction::triggered, this, [targetPath]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(targetPath));
        });
        QAction* b = menu.addAction(QStringLiteral("打开所在文件夹"));
        connect(b, &QAction::triggered, this, [targetPath]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(targetPath).absolutePath()));
        });
    }
    if (mismatch) {
        QAction* a = menu.addAction(QStringLiteral("重新校验"));
        connect(a, &QAction::triggered, this, [this, id]() { m_mgr->resumeTask(id); });
        QAction* b = menu.addAction(QStringLiteral("重新下载"));
        connect(b, &QAction::triggered, this, [this, id]() { m_mgr->redownloadTask(id); });
    }
    if ((t->status == TaskStatus::Completed || mismatch) && !t->md5.isEmpty()) {
        const QString md5 = t->md5;
        QAction* a = menu.addAction(QStringLiteral("复制 MD5"));
        connect(a, &QAction::triggered, this, [md5]() { QApplication::clipboard()->setText(md5); });
    }
    if ((t->status == TaskStatus::Completed || mismatch) && !t->sha256.isEmpty()) {
        const QString sha256 = t->sha256;
        QAction* a = menu.addAction(QStringLiteral("复制 SHA-256"));
        connect(a, &QAction::triggered, this, [sha256]() {
            QApplication::clipboard()->setText(sha256);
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
