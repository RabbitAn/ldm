#pragma once

#include <QString>
#include <QStringList>

// 旧版数据与开机自启迁移：把 Loofah / loofah 或 NeatDM / neatdm-linux 的配置、任务列表、临时文件与自启入口迁移到 LDM / ldm。
// 迁移按文件独立判断，不覆盖已存在的新文件，旧数据保留不删；失败只收集警告，不中断启动。
namespace Migration {

struct Paths {
    QString configFile;      // 旧/新 config.ini 完整路径
    QString tasksFile;       // 旧/新 tasks.json 完整路径
    QString tempDir;         // 旧/新默认临时目录
    QString autostartEntry;  // 旧入口路径（Windows 为 Run 值名）
};

struct Result {
    bool configMigrated = false;
    bool tasksMigrated = false;
    bool tempCopied = false;
    bool autostartMigrated = false;
    QStringList warnings;
};

// 使用显式路径执行迁移，便于单元测试注入临时目录
Result migrateLegacyData(const Paths& oldPaths, const Paths& newPaths, const QString& exePath);

// 按当前平台的旧/新 QStandardPaths 路径执行迁移；由 main() 在单实例锁之后、加载配置之前调用
Result migrateIfNeeded();

}
