#pragma once

#include <QDialog>

#include "core/downloadrequest.h"

class QLineEdit;
class QSpinBox;

// 新建下载对话框
class AddDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AddDialog(QWidget* parent = nullptr);
    DownloadRequest request() const;
    void setUrl(const QString& url);

private slots:
    void browseDir();

private:
    QLineEdit* m_url = nullptr;
    QLineEdit* m_dir = nullptr;
    QLineEdit* m_file = nullptr;
    QLineEdit* m_hash = nullptr;
    QSpinBox* m_conn = nullptr;
};
