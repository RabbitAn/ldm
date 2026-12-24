#include "settingsdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <utility>

#include "core/autostart.h"
#include "core/settings.h"
#include "ui/theme.h"

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("设置"));
    resize(640, 460);
    setMinimumSize(580, 420);
    const Settings& st = Settings::instance();

    auto makePage = []() {
        auto* page = new QWidget;
        auto* lay = new QVBoxLayout(page);
        lay->setContentsMargins(20, 16, 20, 12);
        lay->setSpacing(0);
        auto* form = new QFormLayout;
        form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
        form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        form->setHorizontalSpacing(12);
        form->setVerticalSpacing(10);
        lay->addLayout(form);
        lay->addStretch(1);
        return std::make_pair(page, form);
    };

    // 常规：目录、托盘与自启动
    m_downloadDir = new QLineEdit(st.downloadDirectory, this);
    m_downloadDir->setCursorPosition(0);
    auto* b1 = new QPushButton(QStringLiteral("浏览…"), this);
    b1->setCursor(Qt::PointingHandCursor);
    connect(b1, &QPushButton::clicked, this, &SettingsDialog::browseDownloadDir);
    auto* r1 = new QHBoxLayout;
    r1->setSpacing(6);
    r1->addWidget(m_downloadDir, 1);
    r1->addWidget(b1);

    m_tempDir = new QLineEdit(st.tempDirectory, this);
    m_tempDir->setCursorPosition(0); // 路径较长时默认显示开头，而不是末尾
    auto* b2 = new QPushButton(QStringLiteral("浏览…"), this);
    b2->setCursor(Qt::PointingHandCursor);
    connect(b2, &QPushButton::clicked, this, &SettingsDialog::browseTempDir);
    auto* r2 = new QHBoxLayout;
    r2->setSpacing(6);
    r2->addWidget(m_tempDir, 1);
    r2->addWidget(b2);

    m_tray = new QCheckBox(QStringLiteral("关闭窗口时最小化到托盘"), this);
    m_tray->setChecked(st.minimizeToTray);
    m_autoStart = new QCheckBox(QStringLiteral("开机自动启动（最小化到托盘）"), this);
    m_autoStart->setChecked(isAutostartEnabled());

    // 外观：跟随系统 / 浅色 / 深色，保存后立即生效
    m_themeMode = new QComboBox(this);
    m_themeMode->addItems({QStringLiteral("跟随系统"), QStringLiteral("浅色"),
                           QStringLiteral("深色")});
    switch (Theme::modeFromString(st.themeMode)) {
    case Theme::Mode::Light:
        m_themeMode->setCurrentIndex(1);
        break;
    case Theme::Mode::Dark:
        m_themeMode->setCurrentIndex(2);
        break;
    case Theme::Mode::System:
        break;
    }
    m_themeMode->setFixedWidth(150);

    auto general = makePage();
    general.second->addRow(QStringLiteral("外观"), m_themeMode);
    general.second->addRow(QStringLiteral("下载目录"), r1);
    general.second->addRow(QStringLiteral("临时目录"), r2);
    general.second->addRow(m_tray);
    general.second->addRow(m_autoStart);

    // 下载：连接数、限速与 User-Agent
    m_maxConn = new QSpinBox(this);
    m_maxConn->setRange(1, 32);
    m_maxConn->setValue(st.maxConnections);
    m_maxConn->setFixedWidth(90);
    m_atOnce = new QSpinBox(this);
    m_atOnce->setRange(1, 16);
    m_atOnce->setValue(st.connectionsAtOnce);
    m_atOnce->setFixedWidth(90);
    m_limitKB = new QSpinBox(this);
    m_limitKB->setRange(0, 1000000);
    m_limitKB->setSuffix(QStringLiteral(" KB/s（0 = 不限）"));
    m_limitKB->setValue(static_cast<int>(qMin<qint64>(1000000, st.bandwidthLimit / 1024)));
    m_limitKB->setFixedWidth(190);

    m_useUA = new QCheckBox(QStringLiteral("发送自定义 User-Agent"), this);
    m_useUA->setChecked(st.useUAgent);
    m_verifyHash = new QCheckBox(QStringLiteral("下载完成后校验 MD5 / SHA-256"), this);
    m_verifyHash->setChecked(st.verifyHash);
    m_agent = new QLineEdit(st.defaultAgent, this);
    m_agent->setCursorPosition(0); // 默认显示 UA 开头

    auto download = makePage();
    download.second->addRow(QStringLiteral("每个任务最大连接数"), m_maxConn);
    download.second->addRow(QStringLiteral("同时下载的任务数"), m_atOnce);
    download.second->addRow(QStringLiteral("全局限速"), m_limitKB);
    download.second->addRow(m_useUA);
    download.second->addRow(QStringLiteral("User-Agent"), m_agent);
    download.second->addRow(m_verifyHash);

    // 代理
    m_proxyType = new QComboBox(this);
    m_proxyType->addItems({QStringLiteral("不使用代理"), QStringLiteral("HTTP 代理"),
                           QStringLiteral("SOCKS5 代理")});
    m_proxyType->setCurrentIndex(qBound(0, st.proxyType, 2));
    m_proxyType->setFixedWidth(160);
    m_proxyAddr = new QLineEdit(st.proxyAddress, this);
    m_proxyPort = new QSpinBox(this);
    m_proxyPort->setRange(0, 65535);
    m_proxyPort->setValue(st.proxyPort);
    m_proxyPort->setFixedWidth(90);
    m_proxyUser = new QLineEdit(st.proxyUser, this);
    m_proxyPass = new QLineEdit(st.proxyPassword, this);
    m_proxyPass->setEchoMode(QLineEdit::Password);

    auto proxy = makePage();
    proxy.second->addRow(QStringLiteral("类型"), m_proxyType);
    proxy.second->addRow(QStringLiteral("地址"), m_proxyAddr);
    proxy.second->addRow(QStringLiteral("端口"), m_proxyPort);
    proxy.second->addRow(QStringLiteral("用户名"), m_proxyUser);
    proxy.second->addRow(QStringLiteral("密码"), m_proxyPass);

    // 浏览器集成
    m_chrome = new QCheckBox(QStringLiteral("Chrome / Chromium 页面媒体面板"), this);
    m_chrome->setChecked(st.chromePanel);
    m_fox = new QCheckBox(QStringLiteral("Firefox 页面媒体面板"), this);
    m_fox->setChecked(st.foxPanel);
    m_edge = new QCheckBox(QStringLiteral("Edge 页面媒体面板"), this);
    m_edge->setChecked(st.edgePanel);

    auto integration = makePage();
    auto* hint = new QLabel(
        QStringLiteral("在浏览器中安装官方 NeatDownloadManager 扩展或 Loofah 扩展后，下载会自动交给 Loofah。"), this);
    hint->setObjectName(QStringLiteral("dialogSub"));
    hint->setWordWrap(true);
    integration.second->addRow(hint);
    integration.second->addRow(m_chrome);
    integration.second->addRow(m_fox);
    integration.second->addRow(m_edge);

    auto* nav = new QListWidget(this);
    nav->setObjectName(QStringLiteral("navList"));
    nav->setFixedWidth(132);
    nav->addItems({QStringLiteral("常规"), QStringLiteral("下载"), QStringLiteral("代理"),
                   QStringLiteral("浏览器集成")});
    nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* stack = new QStackedWidget(this);
    stack->addWidget(general.first);
    stack->addWidget(download.first);
    stack->addWidget(proxy.first);
    stack->addWidget(integration.first);
    connect(nav, &QListWidget::currentRowChanged, stack, &QStackedWidget::setCurrentIndex);
    nav->setCurrentRow(0);

    auto* body = new QHBoxLayout;
    body->setSpacing(0);
    body->addWidget(nav);
    body->addWidget(stack, 1);

    auto* buttons = new QHBoxLayout;
    buttons->setContentsMargins(12, 8, 12, 12);
    buttons->setSpacing(6);
    buttons->addStretch(1);
    auto* cancel = new QPushButton(QStringLiteral("取消"), this);
    cancel->setCursor(Qt::PointingHandCursor);
    auto* ok = new QPushButton(QStringLiteral("确定"), this);
    ok->setObjectName(QStringLiteral("primaryButton"));
    ok->setDefault(true);
    ok->setCursor(Qt::PointingHandCursor);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    lay->addLayout(body, 1);
    lay->addLayout(buttons);
}

void SettingsDialog::browseDownloadDir()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择下载目录"),
                                                          m_downloadDir->text());
    if (!dir.isEmpty())
        m_downloadDir->setText(dir);
}

void SettingsDialog::browseTempDir()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择临时目录"),
                                                          m_tempDir->text());
    if (!dir.isEmpty())
        m_tempDir->setText(dir);
}

void SettingsDialog::apply()
{
    Settings& st = Settings::instance();
    st.downloadDirectory = m_downloadDir->text().trimmed();
    st.tempDirectory = m_tempDir->text().trimmed();
    st.maxConnections = m_maxConn->value();
    st.connectionsAtOnce = m_atOnce->value();
    st.bandwidthLimit = static_cast<qint64>(m_limitKB->value()) * 1024;
    st.useUAgent = m_useUA->isChecked();
    st.verifyHash = m_verifyHash->isChecked();
    st.defaultAgent = m_agent->text().trimmed();
    st.proxyType = m_proxyType->currentIndex();
    st.proxyAddress = m_proxyAddr->text().trimmed();
    st.proxyPort = m_proxyPort->value();
    st.proxyUser = m_proxyUser->text();
    st.proxyPassword = m_proxyPass->text();
    st.chromePanel = m_chrome->isChecked();
    st.foxPanel = m_fox->isChecked();
    st.edgePanel = m_edge->isChecked();
    st.minimizeToTray = m_tray->isChecked();
    st.autoStart = m_autoStart->isChecked();
    const Theme::Mode themeMode = m_themeMode->currentIndex() == 1
                                      ? Theme::Mode::Light
                                      : (m_themeMode->currentIndex() == 2 ? Theme::Mode::Dark
                                                                          : Theme::Mode::System);
    st.themeMode = Theme::modeToString(themeMode);
    if (!setAutostartEnabled(st.autoStart, QCoreApplication::applicationFilePath())) {
        // 自启动文件写入失败：回退到实际状态，避免设置与真实状态不一致
        st.autoStart = isAutostartEnabled();
        QMessageBox::warning(this, QStringLiteral("设置"),
                             QStringLiteral("无法写入开机自启设置，请检查权限。"));
    }
    st.save();
}
