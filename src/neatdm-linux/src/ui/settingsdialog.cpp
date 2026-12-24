#include "settingsdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "core/autostart.h"
#include "core/settings.h"

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("设置"));
    setMinimumWidth(560);
    const Settings& st = Settings::instance();

    // 目录
    m_downloadDir = new QLineEdit(st.downloadDirectory, this);
    auto* b1 = new QPushButton(QStringLiteral("浏览…"), this);
    connect(b1, &QPushButton::clicked, this, &SettingsDialog::browseDownloadDir);
    auto* r1 = new QHBoxLayout;
    r1->addWidget(m_downloadDir, 1);
    r1->addWidget(b1);

    m_tempDir = new QLineEdit(st.tempDirectory, this);
    auto* b2 = new QPushButton(QStringLiteral("浏览…"), this);
    connect(b2, &QPushButton::clicked, this, &SettingsDialog::browseTempDir);
    auto* r2 = new QHBoxLayout;
    r2->addWidget(m_tempDir, 1);
    r2->addWidget(b2);

    auto* dirBox = new QGroupBox(QStringLiteral("目录"), this);
    auto* dirForm = new QFormLayout(dirBox);
    dirForm->addRow(QStringLiteral("下载目录："), r1);
    dirForm->addRow(QStringLiteral("临时目录："), r2);

    // 下载
    m_maxConn = new QSpinBox(this);
    m_maxConn->setRange(1, 32);
    m_maxConn->setValue(st.maxConnections);
    m_atOnce = new QSpinBox(this);
    m_atOnce->setRange(1, 16);
    m_atOnce->setValue(st.connectionsAtOnce);
    m_limitKB = new QSpinBox(this);
    m_limitKB->setRange(0, 1000000);
    m_limitKB->setSuffix(QStringLiteral(" KB/s（0 = 不限）"));
    m_limitKB->setValue(static_cast<int>(qMin<qint64>(1000000, st.bandwidthLimit / 1024)));

    m_useUA = new QCheckBox(QStringLiteral("发送自定义 User-Agent"), this);
    m_useUA->setChecked(st.useUAgent);
    m_agent = new QLineEdit(st.defaultAgent, this);

    auto* dlBox = new QGroupBox(QStringLiteral("下载"), this);
    auto* dlForm = new QFormLayout(dlBox);
    dlForm->addRow(QStringLiteral("每个任务最大连接数："), m_maxConn);
    dlForm->addRow(QStringLiteral("同时下载的任务数："), m_atOnce);
    dlForm->addRow(QStringLiteral("全局限速："), m_limitKB);
    dlForm->addRow(m_useUA);
    dlForm->addRow(QStringLiteral("User-Agent："), m_agent);

    // 代理
    m_proxyType = new QComboBox(this);
    m_proxyType->addItems({QStringLiteral("不使用代理"), QStringLiteral("HTTP 代理"),
                           QStringLiteral("SOCKS5 代理")});
    m_proxyType->setCurrentIndex(qBound(0, st.proxyType, 2));
    m_proxyAddr = new QLineEdit(st.proxyAddress, this);
    m_proxyPort = new QSpinBox(this);
    m_proxyPort->setRange(0, 65535);
    m_proxyPort->setValue(st.proxyPort);
    m_proxyUser = new QLineEdit(st.proxyUser, this);
    m_proxyPass = new QLineEdit(st.proxyPassword, this);
    m_proxyPass->setEchoMode(QLineEdit::Password);

    auto* proxyBox = new QGroupBox(QStringLiteral("代理"), this);
    auto* proxyForm = new QFormLayout(proxyBox);
    proxyForm->addRow(QStringLiteral("类型："), m_proxyType);
    proxyForm->addRow(QStringLiteral("地址："), m_proxyAddr);
    proxyForm->addRow(QStringLiteral("端口："), m_proxyPort);
    proxyForm->addRow(QStringLiteral("用户名："), m_proxyUser);
    proxyForm->addRow(QStringLiteral("密码："), m_proxyPass);

    // 浏览器扩展
    m_chrome = new QCheckBox(QStringLiteral("Chrome / Chromium 页面媒体面板"), this);
    m_chrome->setChecked(st.chromePanel);
    m_fox = new QCheckBox(QStringLiteral("Firefox 页面媒体面板"), this);
    m_fox->setChecked(st.foxPanel);
    m_edge = new QCheckBox(QStringLiteral("Edge 页面媒体面板"), this);
    m_edge->setChecked(st.edgePanel);
    m_tray = new QCheckBox(QStringLiteral("关闭窗口时最小化到托盘"), this);
    m_tray->setChecked(st.minimizeToTray);
    m_autoStart = new QCheckBox(QStringLiteral("开机自动启动（最小化到托盘）"), this);
    m_autoStart->setChecked(isAutostartEnabled());

    auto* extBox = new QGroupBox(QStringLiteral("浏览器扩展"), this);
    auto* extForm = new QVBoxLayout(extBox);
    extForm->addWidget(m_chrome);
    extForm->addWidget(m_fox);
    extForm->addWidget(m_edge);
    extForm->addWidget(m_tray);
    extForm->addWidget(m_autoStart);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* lay = new QVBoxLayout(this);
    lay->addWidget(dirBox);
    lay->addWidget(dlBox);
    lay->addWidget(proxyBox);
    lay->addWidget(extBox);
    lay->addWidget(buttons);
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
    if (!setAutostartEnabled(st.autoStart, QCoreApplication::applicationFilePath())) {
        // 自启动文件写入失败：回退到实际状态，避免设置与真实状态不一致
        st.autoStart = isAutostartEnabled();
        QMessageBox::warning(this, QStringLiteral("设置"),
                             QStringLiteral("无法更新开机自启动设置，请检查自启动目录的写入权限。"));
    }
    st.save();
}
