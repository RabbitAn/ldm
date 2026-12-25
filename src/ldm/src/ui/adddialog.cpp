#include "adddialog.h"

#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

#include "core/hashutils.h"
#include "core/settings.h"

AddDialog::AddDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("新建下载"));
    setMinimumWidth(480);

    QLabel* title = new QLabel(QStringLiteral("新建下载"), this);
    title->setObjectName(QStringLiteral("dialogTitle"));
    QLabel* sub = new QLabel(QStringLiteral("粘贴下载地址，选择保存位置和连接数。"), this);
    sub->setObjectName(QStringLiteral("dialogSub"));

    m_url = new QLineEdit(this);
    m_url->setObjectName(QStringLiteral("monoInput"));
    m_url->setPlaceholderText(QStringLiteral("https://example.com/file.zip"));

    m_dir = new QLineEdit(this);
    m_dir->setText(Settings::instance().downloadDirectory);
    m_dir->setCursorPosition(0);
    auto* browse = new QPushButton(QStringLiteral("浏览…"), this);
    browse->setCursor(Qt::PointingHandCursor);
    connect(browse, &QPushButton::clicked, this, &AddDialog::browseDir);
    auto* dirRow = new QHBoxLayout;
    dirRow->setSpacing(6);
    dirRow->addWidget(m_dir, 1);
    dirRow->addWidget(browse);

    m_file = new QLineEdit(this);
    m_file->setPlaceholderText(QStringLiteral("留空则根据地址自动确定"));

    m_hash = new QLineEdit(this);
    m_hash->setObjectName(QStringLiteral("monoInput"));
    m_hash->setPlaceholderText(QStringLiteral("可选：MD5（32 位）或 SHA-256（64 位）"));

    m_conn = new QSpinBox(this);
    m_conn->setRange(1, 32);
    m_conn->setValue(Settings::instance().maxConnections);
    m_conn->setSuffix(QStringLiteral(" 个"));
    m_conn->setFixedWidth(90);

    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(8);
    form->addRow(QStringLiteral("下载地址"), m_url);
    form->addRow(QStringLiteral("保存到"), dirRow);
    form->addRow(QStringLiteral("文件名"), m_file);
    form->addRow(QStringLiteral("校验值"), m_hash);
    form->addRow(QStringLiteral("连接数"), m_conn);

    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(6);
    buttons->addStretch(1);
    auto* cancel = new QPushButton(QStringLiteral("取消"), this);
    cancel->setCursor(Qt::PointingHandCursor);
    auto* ok = new QPushButton(QStringLiteral("开始下载"), this);
    ok->setObjectName(QStringLiteral("primaryButton"));
    ok->setDefault(true);
    ok->setCursor(Qt::PointingHandCursor);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(ok, &QPushButton::clicked, this, [this]() {
        if (m_url->text().trimmed().isEmpty()) {
            m_url->setFocus();
            return;
        }
        // 校验值可选；非空时必须是合法的 MD5 或 SHA-256 十六进制串
        if (!m_hash->text().trimmed().isEmpty()
            && parseExpectedHash(m_hash->text()).value.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("校验值格式不正确"),
                                 QStringLiteral("请输入 32 位十六进制 MD5 或 64 位十六进制 SHA-256，"
                                                "可包含空格、冒号或 0x 前缀。"));
            m_hash->setFocus();
            m_hash->selectAll();
            return;
        }
        accept();
    });
    buttons->addWidget(cancel);
    buttons->addWidget(ok);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(18, 16, 18, 14);
    lay->setSpacing(2);
    lay->addWidget(title);
    lay->addWidget(sub);
    lay->addSpacing(12);
    lay->addLayout(form);
    lay->addSpacing(12);
    lay->addLayout(buttons);
}

void AddDialog::setUrl(const QString& url)
{
    m_url->setText(url);
    m_url->setCursorPosition(0);
}

void AddDialog::browseDir()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择保存目录"),
                                                          m_dir->text());
    if (!dir.isEmpty())
        m_dir->setText(dir);
}

DownloadRequest AddDialog::request() const
{
    DownloadRequest r;
    r.url = m_url->text().trimmed();
    r.directory = m_dir->text().trimmed();
    r.fileNameHint = m_file->text().trimmed();
    r.expectedHash = m_hash->text().trimmed();
    r.connections = m_conn->value();
    r.origin = QStringLiteral("user");
    return r;
}
