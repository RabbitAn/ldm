#pragma once

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;

// 设置对话框
class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);
    void apply();

private slots:
    void browseDownloadDir();
    void browseTempDir();

private:
    QLineEdit* m_downloadDir = nullptr;
    QLineEdit* m_tempDir = nullptr;
    QComboBox* m_themeMode = nullptr;
    QSpinBox* m_maxConn = nullptr;
    QSpinBox* m_atOnce = nullptr;
    QSpinBox* m_limitKB = nullptr;
    QCheckBox* m_useUA = nullptr;
    QCheckBox* m_verifyHash = nullptr;
    QLineEdit* m_agent = nullptr;
    QComboBox* m_proxyType = nullptr;
    QLineEdit* m_proxyAddr = nullptr;
    QSpinBox* m_proxyPort = nullptr;
    QLineEdit* m_proxyUser = nullptr;
    QLineEdit* m_proxyPass = nullptr;
    QCheckBox* m_chrome = nullptr;
    QCheckBox* m_fox = nullptr;
    QCheckBox* m_edge = nullptr;
    QCheckBox* m_tray = nullptr;
    QCheckBox* m_autoStart = nullptr;
};
