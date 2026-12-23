#include "adddialog.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

#include "core/settings.h"

AddDialog::AddDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("新建下载"));
    setMinimumWidth(520);

    m_url = new QLineEdit(this);
    m_url->setPlaceholderText(QStringLiteral("https://example.com/file.zip"));
    m_url->setClearButtonEnabled(true);

    m_dir = new QLineEdit(this);
    m_dir->setText(Settings::instance().downloadDirectory);
    auto* browse = new QPushButton(QStringLiteral("浏览…"), this);
    connect(browse, &QPushButton::clicked, this, &AddDialog::browseDir);
    auto* dirRow = new QHBoxLayout;
    dirRow->addWidget(m_dir, 1);
    dirRow->addWidget(browse);

    m_file = new QLineEdit(this);
    m_file->setPlaceholderText(QStringLiteral("留空则根据地址 / 服务器响应自动确定"));

    m_conn = new QSpinBox(this);
    m_conn->setRange(1, 32);
    m_conn->setValue(Settings::instance().maxConnections);
    m_conn->setSuffix(QStringLiteral(" 个连接"));

    auto* form = new QFormLayout;
    form->addRow(QStringLiteral("下载地址："), m_url);
    form->addRow(QStringLiteral("保存到："), dirRow);
    form->addRow(QStringLiteral("文件名："), m_file);
    form->addRow(QStringLiteral("连接数："), m_conn);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("开始下载"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        if (m_url->text().trimmed().isEmpty()) {
            m_url->setFocus();
            return;
        }
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* lay = new QVBoxLayout(this);
    lay->addLayout(form);
    lay->addWidget(buttons);
}

void AddDialog::setUrl(const QString& url)
{
    m_url->setText(url);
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
    r.connections = m_conn->value();
    r.origin = QStringLiteral("user");
    return r;
}
