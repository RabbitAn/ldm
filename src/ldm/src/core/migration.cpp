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

#include <cstring>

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

// 稀疏感知的临时文件复制：旧版用 QFile::resize 预分配 .part，留下的是稀疏文件，
// QFile::copy 会逐字节读写并让目标完全占用磁盘（800 MiB 稀疏 -> 800 MiB 实占）。
// 这里按块读取，全零块跳过不写，只写入非零块；目标先 resize 到源大小，
// 在支持稀疏文件的文件系统上目标保持稀疏，不支持时也不会写入全零块。失败时清理残留目标。
bool copyFileSparse(const QString& src, const QString& dst)
{
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly))
        return false;
    QFile out(dst);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const qint64 size = in.size();
    bool ok = out.resize(size);
    if (ok && size > 0) {
        const qint64 chunk = 64 * 1024;
        const QByteArray zeros(chunk, 0);
        for (qint64 pos = 0; ok && pos < size;) {
            const qint64 want = qMin(chunk, size - pos);
            const QByteArray buf = in.read(want);
            if (buf.size() != want) {
                ok = false;
                break;
            }
            // 全零块不写：目标已 resize，空洞读出来就是零
            if (memcmp(buf.constData(), zeros.constData(), size_t(want)) != 0)
                ok = out.seek(pos) && out.write(buf) == want;
            pos += want;
        }
    }
    if (ok)
        ok = out.size() == size;
    out.close();
    if (!ok)
        QFile::remove(dst);
    return ok;
}

// 复制单个临时文件：目标已存在则跳过（不覆盖）；失败记入 warnings
bool copyTempFileIfMissing(const QString& src, const QString& dst, QStringList& warnings)
{
    if (QFileInfo::exists(dst))
        return false;
    // 回填时新临时目录可能已被清空或删除，先补建父目录
    const QString parent = QFileInfo(dst).absolutePath();
    if (!QDir().mkpath(parent)) {
        warnings << QStringLiteral("无法创建目录：%1").arg(parent);
        return false;
    }
    if (!copyFileSparse(src, dst)) {
        warnings << QStringLiteral("无法复制临时文件：%1 -> %2").arg(src, dst);
        return false;
    }
    return true;
}

// 递归复制目录下的临时文件（含隐藏文件与 .parts 子目录），目标已存在的文件跳过；返回实际复制的文件数。
// 目录符号链接一律跳过，避免复制时成环或把链接目标复制进来。
int copyTempFilesInDir(const QString& srcDir, const QString& dstDir, QStringList& warnings)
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
        if (fi.isSymLink()) {
            warnings << QStringLiteral("已跳过符号链接：%1").arg(fi.absoluteFilePath());
            continue;
        }
        const QString dstPath = QDir(dstDir).filePath(fi.fileName());
        if (fi.isDir())
            copied += copyTempFilesInDir(fi.absoluteFilePath(), dstPath, warnings);
        else if (copyTempFileIfMissing(fi.absoluteFilePath(), dstPath, warnings))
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
    // 新配置已明确关闭自启时尊重用户选择：旧配置残留的 AppAutoStart=true
    // 或删除失败的旧自启入口都不应在每次启动时重新启用自启
    bool newConfigDisablesAutostart = false;
    if (newConfigExists) {
        QSettings newSettings(newPaths.configFile, QSettings::IniFormat);
        newConfigDisablesAutostart = newSettings.contains(QStringLiteral("AppAutoStart"))
                                     && !newSettings.value(QStringLiteral("AppAutoStart")).toBool();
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
            if (err.error != QJsonParseError::NoError) {
                result.warnings << QStringLiteral("旧任务文件解析失败：%1（%2）")
                                       .arg(oldPaths.tasksFile, err.errorString());
            } else if (!doc.isArray()) {
                result.warnings << QStringLiteral("旧任务文件格式无效（应为 JSON 数组）：%1")
                                       .arg(oldPaths.tasksFile);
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

    // 3. 临时文件复制：
    //    a) 首次迁移（任务 tempPath 改写或配置默认临时目录改写）时，递归复制旧默认临时目录；
    //    b) 之后每次启动，若新 tasks.json 已存在且有任务的 tempPath 位于新默认临时目录下，
    //       只检查这些任务引用的文件（<tempPath> 及同目录的 <id>.parts/），
    //       新目录缺失而旧目录存在的一律补齐（已有文件不覆盖，未引用的文件不复制），
    //       保证首次复制失败或中途中断后，后续启动仍能回填临时文件。
    //       已完成任务不再回填（其临时文件已改名移走，旧目录中的残留是过期数据）；
    //       旧目录中没有对应文件的任务（新版本中新建的任务）直接跳过，不产生警告。
    if (configTempRewritten || rewrittenTasks > 0) {
        const int copied = copyTempFilesInDir(oldPaths.tempDir, newPaths.tempDir, result.warnings);
        result.tempCopied = copied > 0;
    } else if (QFile::exists(newPaths.tasksFile) && QDir(oldPaths.tempDir).exists()) {
        QFile in(newPaths.tasksFile);
        if (!in.open(QIODevice::ReadOnly)) {
            result.warnings << QStringLiteral("无法读取新任务文件，跳过临时文件回填：%1")
                                   .arg(newPaths.tasksFile);
        } else {
            const QJsonDocument doc = QJsonDocument::fromJson(in.readAll());
            in.close();
            if (!doc.isArray()) {
                result.warnings << QStringLiteral("新任务文件格式无效（应为 JSON 数组），跳过临时文件回填：%1")
                                       .arg(newPaths.tasksFile);
            } else {
                int copied = 0;
                const QJsonArray arr = doc.array();
                for (const QJsonValue& v : arr) {
                    if (!v.isObject())
                        continue;
                    const QJsonObject obj = v.toObject();
                    // 已完成任务的临时文件已改名移走，不回填旧目录中的过期残留
                    if (obj.value(QStringLiteral("status")).toString() == QLatin1String("completed"))
                        continue;
                    const QString tempPath = obj.value(QStringLiteral("tempPath")).toString();
                    QString oldTempPath;
                    if (!rewritePathPrefix(tempPath, newPaths.tempDir, oldPaths.tempDir, &oldTempPath))
                        continue;
                    // 任务主文件：旧文件不存在时静默跳过
                    if (QFile::exists(oldTempPath)
                        && copyTempFileIfMissing(oldTempPath, tempPath, result.warnings)) {
                        ++copied;
                    }
                    // 分片目录：<tempPath 同目录>/<id>.parts
                    const QString id = obj.value(QStringLiteral("id")).toString();
                    if (!id.isEmpty()) {
                        const QString oldParts = QFileInfo(oldTempPath).absolutePath()
                                                 + QLatin1Char('/') + id + QStringLiteral(".parts");
                        const QString newParts = QFileInfo(tempPath).absolutePath()
                                                 + QLatin1Char('/') + id + QStringLiteral(".parts");
                        if (QDir(oldParts).exists())
                            copied += copyTempFilesInDir(oldParts, newParts, result.warnings);
                    }
                }
                result.tempCopied = copied > 0;
            }
        }
    }

    // 4. 开机自启：旧入口存在或旧配置 AppAutoStart=true 时写入新入口并删除旧入口；
    //    新配置明确关闭自启时只清理旧入口，不写入新入口
    const bool oldEntryExists = legacyAutostartExists(oldPaths.autostartEntry);
    if (newConfigDisablesAutostart) {
        if (oldEntryExists)
            removeLegacyAutostart(oldPaths.autostartEntry, result.warnings);
    } else if (oldEntryExists || oldAutoStart) {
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

    // 按优先级准备旧版路径：先迁移 Loofah，再尝试 NeatDM（缺失文件由前者决定，不覆盖已有新文件）
    struct LegacySource {
        QString org;
        QString app;
        QString autostartEntry;
    };
    QList<LegacySource> sources;
#if defined(Q_OS_WIN)
    sources.append({QStringLiteral("Loofah"), QStringLiteral("loofah"), QStringLiteral("Loofah")});
    sources.append({QStringLiteral("NeatDM"), QStringLiteral("neatdm-linux"), QStringLiteral("NeatDM")});
#elif defined(Q_OS_MACOS)
    sources.append({QStringLiteral("Loofah"), QStringLiteral("loofah"),
                    QDir::homePath() + QStringLiteral("/Library/LaunchAgents/com.loofah.loofah.plist")});
    sources.append({QStringLiteral("NeatDM"), QStringLiteral("neatdm-linux"),
                    QDir::homePath() + QStringLiteral("/Library/LaunchAgents/com.neatdm.neatdm-linux.plist")});
#else
    sources.append({QStringLiteral("Loofah"), QStringLiteral("loofah"),
                    QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                        + QStringLiteral("/autostart/loofah.desktop")});
    sources.append({QStringLiteral("NeatDM"), QStringLiteral("neatdm-linux"),
                    QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                        + QStringLiteral("/autostart/neatdm-linux.desktop")});
#endif

    // 切换回调用方的新标识（当前组织名/应用名），计算新路径
    QCoreApplication::setOrganizationName(savedOrg);
    QCoreApplication::setApplicationName(savedApp);
    Paths newPaths;
    newPaths.configFile = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                          + QStringLiteral("/config.ini");
    newPaths.tasksFile = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                         + QStringLiteral("/tasks.json");
    newPaths.tempDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                       + QStringLiteral("/temp");
    newPaths.autostartEntry = autostartFilePath();

    Result result;
    for (const LegacySource& src : sources) {
        QCoreApplication::setOrganizationName(src.org);
        QCoreApplication::setApplicationName(src.app);
        Paths oldPaths;
        oldPaths.configFile = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                              + QStringLiteral("/config.ini");
        oldPaths.tasksFile = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                             + QStringLiteral("/tasks.json");
        oldPaths.tempDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                           + QStringLiteral("/temp");
        oldPaths.autostartEntry = src.autostartEntry;
        QCoreApplication::setOrganizationName(savedOrg);
        QCoreApplication::setApplicationName(savedApp);

        const Result r = migrateLegacyData(oldPaths, newPaths, QCoreApplication::applicationFilePath());
        result.configMigrated = result.configMigrated || r.configMigrated;
        result.tasksMigrated = result.tasksMigrated || r.tasksMigrated;
        result.tempCopied = result.tempCopied || r.tempCopied;
        result.autostartMigrated = result.autostartMigrated || r.autostartMigrated;
        result.warnings += r.warnings;
    }
    return result;
}
} // namespace Migration
