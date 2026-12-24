#include "migration.h"

#include "autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace {

// 路径比较时的分隔符/末尾斜杠归一化
QString cleanDirPath(const QString& path)
{
    if (path.isEmpty())
        return path;
    QString p = QDir::cleanPath(path);
    while (p.size() > 1 && p.endsWith(QLatin1Char('/')))
        p.chop(1);
    return p;
}

Qt::CaseSensitivity pathCaseSensitivity()
{
#if defined(Q_OS_WIN)
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

bool samePath(const QString& a, const QString& b)
{
    return cleanDirPath(a).compare(cleanDirPath(b), pathCaseSensitivity()) == 0;
}

// 若 path 位于 oldDir 下（等于 oldDir 或以 oldDir + "/" 开头），把前缀改写为 newDir
bool rewritePathPrefix(const QString& path, const QString& oldDir, const QString& newDir,
                       QString* rewritten)
{
    const QString p = cleanDirPath(path);
    const QString o = cleanDirPath(oldDir);
    const QString n = cleanDirPath(newDir);
    if (p.isEmpty() || o.isEmpty() || n.isEmpty())
        return false;
    const Qt::CaseSensitivity cs = pathCaseSensitivity();
    if (p.compare(o, cs) == 0) {
        *rewritten = n;
        return true;
    }
    const QString prefix = o.endsWith(QLatin1Char('/')) ? o : o + QLatin1Char('/');
    if (!p.startsWith(prefix, cs))
        return false;
    const QString rest = p.mid(prefix.length());
    *rewritten = n.endsWith(QLatin1Char('/')) ? n + rest : n + QLatin1Char('/') + rest;
    return true;
}

// 复制单个文件：目标已存在则跳过（不覆盖），失败记入 warnings
bool copyFileIfMissing(const QString& src, const QString& dst, QStringList& warnings)
{
    if (QFileInfo::exists(dst))
        return false;
    const QString parent = QFileInfo(dst).absolutePath();
    if (!QDir().mkpath(parent)) {
        warnings << QStringLiteral("无法创建目录：%1").arg(parent);
        return false;
    }
    if (!QFile::copy(src, dst)) {
        warnings << QStringLiteral("无法复制文件：%1 -> %2").arg(src, dst);
        return false;
    }
    return true;
}

// 递归复制目录（含隐藏文件与 .parts 子目录），目标已存在的文件跳过；返回实际复制的文件数
int copyDirRecursive(const QString& srcDir, const QString& dstDir, QStringList& warnings)
{
    QDir src(srcDir);
    if (!src.exists())
        return 0;
    if (!QDir().mkpath(dstDir)) {
        warnings << QStringLiteral("无法创建目录：%1").arg(dstDir);
        return 0;
    }
    int copied = 0;
    const QFileInfoList entries = src.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo& fi : entries) {
        const QString dstPath = QDir(dstDir).filePath(fi.fileName());
        if (fi.isDir())
            copied += copyDirRecursive(fi.absoluteFilePath(), dstPath, warnings);
        else if (copyFileIfMissing(fi.absoluteFilePath(), dstPath, warnings))
            ++copied;
    }
    return copied;
}

#if defined(Q_OS_WIN)
const QString kRunKey = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");

bool legacyAutostartExists(const QString& entry)
{
    if (entry.isEmpty())
        return false;
    QSettings reg(kRunKey, QSettings::NativeFormat);
    return reg.contains(entry);
}

bool removeLegacyAutostart(const QString& entry, QStringList& warnings)
{
    if (entry.isEmpty())
        return true;
    QSettings reg(kRunKey, QSettings::NativeFormat);
    reg.remove(entry);
    reg.sync();
    if (reg.status() != QSettings::NoError) {
        warnings << QStringLiteral("无法删除旧开机自启注册表值：%1").arg(entry);
        return false;
    }
    return true;
}

bool newAutostartPresent(const Migration::Paths& newPaths)
{
    Q_UNUSED(newPaths);
    return isAutostartEnabled();
}
#else
bool legacyAutostartExists(const QString& entry)
{
    return !entry.isEmpty() && QFile::exists(entry);
}

bool removeLegacyAutostart(const QString& entry, QStringList& warnings)
{
    if (entry.isEmpty() || !QFile::exists(entry))
        return true;
    if (!QFile::remove(entry)) {
        warnings << QStringLiteral("无法删除旧开机自启入口：%1").arg(entry);
        return false;
    }
    return true;
}

bool newAutostartPresent(const Migration::Paths& newPaths)
{
    return isAutostartEnabled()
           || (!newPaths.autostartEntry.isEmpty() && QFile::exists(newPaths.autostartEntry));
}
#endif

} // namespace

namespace Migration {

Result migrateLegacyData(const Paths& oldPaths, const Paths& newPaths, const QString& exePath)
{
    Result result;

    const bool oldConfigExists = QFile::exists(oldPaths.configFile);
    const bool newConfigExists = QFile::exists(newPaths.configFile);
    QString oldTempSetting;
    bool oldAutoStart = false;
    if (oldConfigExists) {
        QSettings oldSettings(oldPaths.configFile, QSettings::IniFormat);
        oldTempSetting = oldSettings.value(QStringLiteral("TempDirectory")).toString();
        oldAutoStart = oldSettings.value(QStringLiteral("AppAutoStart"), false).toBool();
    }
    // 新配置已明确关闭自启时尊重用户选择，避免旧配置残留的 AppAutoStart=true 反复启用自启
    if (oldAutoStart && newConfigExists) {
        QSettings newSettings(newPaths.configFile, QSettings::IniFormat);
        if (newSettings.contains(QStringLiteral("AppAutoStart"))
            && !newSettings.value(QStringLiteral("AppAutoStart")).toBool())
            oldAutoStart = false;
    }

    // 1. 配置迁移：旧配置存在且新配置不存在时才迁移
    bool configTempRewritten = false;
    if (oldConfigExists && !newConfigExists) {
        const QString parent = QFileInfo(newPaths.configFile).absolutePath();
        if (!QDir().mkpath(parent)) {
            result.warnings << QStringLiteral("无法创建配置目录：%1").arg(parent);
        } else if (!QFile::copy(oldPaths.configFile, newPaths.configFile)) {
            result.warnings << QStringLiteral("无法复制配置文件：%1 -> %2")
                                   .arg(oldPaths.configFile, newPaths.configFile);
        } else {
            result.configMigrated = true;
            // 旧配置未设置 TempDirectory 时按默认处理，新默认即新路径，无需改写；
            // 显式等于旧默认临时目录时改写为新默认；自定义目录原样保留
            if (!oldTempSetting.isEmpty() && samePath(oldTempSetting, oldPaths.tempDir)) {
                QSettings newSettings(newPaths.configFile, QSettings::IniFormat);
                newSettings.setValue(QStringLiteral("TempDirectory"), newPaths.tempDir);
                newSettings.sync();
                if (newSettings.status() != QSettings::NoError) {
                    result.warnings << QStringLiteral("无法改写新配置 TempDirectory：%1")
                                           .arg(newPaths.configFile);
                } else {
                    configTempRewritten = true;
                }
            }
        }
    }

    // 2. 任务迁移：旧任务存在且新任务不存在时才迁移；逐任务改写位于旧默认临时目录下的 tempPath
    int rewrittenTasks = 0;
    if (QFile::exists(oldPaths.tasksFile) && !QFile::exists(newPaths.tasksFile)) {
        QFile in(oldPaths.tasksFile);
        if (!in.open(QIODevice::ReadOnly)) {
            result.warnings << QStringLiteral("无法读取旧任务文件：%1").arg(oldPaths.tasksFile);
        } else {
            const QByteArray data = in.readAll();
            in.close();
            QJsonParseError err;
            const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
            if (err.error != QJsonParseError::NoError || !doc.isArray()) {
                result.warnings << QStringLiteral("旧任务文件解析失败：%1（%2）")
                                       .arg(oldPaths.tasksFile, err.errorString());
            } else {
                QJsonArray arr = doc.array();
                for (int i = 0; i < arr.size(); ++i) {
                    if (!arr.at(i).isObject())
                        continue;
                    QJsonObject obj = arr.at(i).toObject();
                    const QString tempPath = obj.value(QStringLiteral("tempPath")).toString();
                    if (tempPath.isEmpty())
                        continue;
                    QString newTempPath;
                    if (rewritePathPrefix(tempPath, oldPaths.tempDir, newPaths.tempDir,
                                          &newTempPath)) {
                        obj.insert(QStringLiteral("tempPath"), newTempPath);
                        arr.replace(i, obj);
                        ++rewrittenTasks;
                    }
                }
                const QString parent = QFileInfo(newPaths.tasksFile).absolutePath();
                if (!QDir().mkpath(parent)) {
                    result.warnings << QStringLiteral("无法创建任务数据目录：%1").arg(parent);
                } else {
                    QSaveFile out(newPaths.tasksFile);
                    if (!out.open(QIODevice::WriteOnly)) {
                        result.warnings << QStringLiteral("无法写入新任务文件：%1")
                                               .arg(newPaths.tasksFile);
                    } else {
                        const QByteArray json = QJsonDocument(arr).toJson(QJsonDocument::Indented);
                        if (out.write(json) != json.size()) {
                            out.cancelWriting();
                            result.warnings << QStringLiteral("写入新任务文件失败：%1")
                                                   .arg(newPaths.tasksFile);
                        } else if (!out.commit()) {
                            result.warnings << QStringLiteral("提交新任务文件失败：%1")
                                                   .arg(newPaths.tasksFile);
                        } else {
                            result.tasksMigrated = true;
                        }
                    }
                }
            }
        }
    }

    // 3. 临时文件复制：只要发生任务 tempPath 改写或配置默认临时目录改写，就递归复制旧默认临时目录
    if (configTempRewritten || rewrittenTasks > 0) {
        const int copied = copyDirRecursive(oldPaths.tempDir, newPaths.tempDir, result.warnings);
        result.tempCopied = copied > 0;
    }

    // 4. 开机自启：旧入口存在或旧配置 AppAutoStart=true 时写入新入口并删除旧入口
    const bool oldEntryExists = legacyAutostartExists(oldPaths.autostartEntry);
    if (oldEntryExists || oldAutoStart) {
        if (newAutostartPresent(newPaths)) {
            // 新入口已存在：不覆盖，仅清理可能残留的旧入口，保证重复调用稳定
            if (oldEntryExists)
                removeLegacyAutostart(oldPaths.autostartEntry, result.warnings);
        } else if (!setAutostartEnabled(true, exePath)) {
            result.warnings << QStringLiteral("无法写入新开机自启入口");
        } else {
            result.autostartMigrated = true;
            if (oldEntryExists)
                removeLegacyAutostart(oldPaths.autostartEntry, result.warnings);
        }
    }

    return result;
}

Result migrateIfNeeded()
{
    const QString savedOrg = QCoreApplication::organizationName();
    const QString savedApp = QCoreApplication::applicationName();

    // 临时切换为旧标识，计算旧版路径
    QCoreApplication::setOrganizationName(QStringLiteral("NeatDM"));
    QCoreApplication::setApplicationName(QStringLiteral("neatdm-linux"));
    Paths oldPaths;
    oldPaths.configFile = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                          + QStringLiteral("/config.ini");
    oldPaths.tasksFile = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                         + QStringLiteral("/tasks.json");
    oldPaths.tempDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                       + QStringLiteral("/temp");
#if defined(Q_OS_WIN)
    oldPaths.autostartEntry = QStringLiteral("NeatDM");
#elif defined(Q_OS_MACOS)
    oldPaths.autostartEntry = QDir::homePath()
                              + QStringLiteral("/Library/LaunchAgents/com.neatdm.neatdm-linux.plist");
#else
    oldPaths.autostartEntry = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                              + QStringLiteral("/autostart/neatdm-linux.desktop");
#endif

    // 恢复新标识，计算新路径
    QCoreApplication::setOrganizationName(QStringLiteral("Loofah"));
    QCoreApplication::setApplicationName(QStringLiteral("loofah"));
    Paths newPaths;
    newPaths.configFile = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                          + QStringLiteral("/config.ini");
    newPaths.tasksFile = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                         + QStringLiteral("/tasks.json");
    newPaths.tempDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                       + QStringLiteral("/temp");
    newPaths.autostartEntry = autostartFilePath();

    const Result result =
        migrateLegacyData(oldPaths, newPaths, QCoreApplication::applicationFilePath());

    QCoreApplication::setOrganizationName(savedOrg);
    QCoreApplication::setApplicationName(savedApp);
    return result;
}

} // namespace Migration
