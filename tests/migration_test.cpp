#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QStringList>
#include <cstdio>
#if defined(Q_OS_LINUX)
#include <sys/stat.h>
#endif
#include "core/autostart.h"
#include "core/migration.h"

// 测试辅助：写文本文件（自动创建父目录）
static bool writeTextFile(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const bool ok = f.write(data) == data.size();
    f.close();
    return ok;
}

static QByteArray readAll(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    return f.readAll();
}

// autoStart：0 不写该键，1 写 true，2 写 false
static void writeConfig(const QString& path, const QString& tempDir, int autoStart,
                        bool setTemp = true, const QString& downloadDir = QString())
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSettings s(path, QSettings::IniFormat);
    if (setTemp)
        s.setValue(QStringLiteral("TempDirectory"), tempDir);
    if (!downloadDir.isEmpty())
        s.setValue(QStringLiteral("DownloadDirectory"), downloadDir);
    if (autoStart == 1)
        s.setValue(QStringLiteral("AppAutoStart"), true);
    else if (autoStart == 2)
        s.setValue(QStringLiteral("AppAutoStart"), false);
    s.sync();
}

static QString configValue(const QString& path, const QString& key)
{
    QSettings s(path, QSettings::IniFormat);
    return s.value(key).toString();
}

static bool writeTasks(const QString& path, const QJsonArray& arr)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const QByteArray data = QJsonDocument(arr).toJson(QJsonDocument::Indented);
    const bool ok = f.write(data) == data.size();
    f.close();
    return ok;
}

static QJsonArray readTasks(const QString& path)
{
    const QByteArray data = readAll(path);
    return QJsonDocument::fromJson(data).array();
}

struct PathSet {
    QString oldRoot;
    QString newRoot;
    Migration::Paths oldPaths;
    Migration::Paths newPaths;
};

// 构造不依赖真实用户目录的旧/新路径；新自启使用真实的 autostartFilePath（测试运行时 XDG_CONFIG_HOME 指向临时目录）
static PathSet makePathSet(const QString& root)
{
    PathSet p;
    p.oldRoot = root + QStringLiteral("/old");
    p.newRoot = root + QStringLiteral("/new");
    p.oldPaths.configFile = p.oldRoot + QStringLiteral("/config/config.ini");
    p.oldPaths.tasksFile = p.oldRoot + QStringLiteral("/data/tasks.json");
    p.oldPaths.tempDir = p.oldRoot + QStringLiteral("/cache/temp");
    p.oldPaths.autostartEntry = p.oldRoot + QStringLiteral("/autostart/neatdm-linux.desktop");
    p.newPaths.configFile = p.newRoot + QStringLiteral("/config/config.ini");
    p.newPaths.tasksFile = p.newRoot + QStringLiteral("/data/tasks.json");
    p.newPaths.tempDir = p.newRoot + QStringLiteral("/cache/temp");
    p.newPaths.autostartEntry = autostartFilePath();
    return p;
}

int main(int argc, char** argv)
{
    // 无条件把 XDG 配置/数据/缓存目录指向临时目录，避免测试触碰真实用户目录或自启入口
    QTemporaryDir xdgRoot;
    const QString xdgConfigHome = xdgRoot.path() + QStringLiteral("/config");
    const QString xdgDataHome = xdgRoot.path() + QStringLiteral("/data");
    const QString xdgCacheHome = xdgRoot.path() + QStringLiteral("/cache");
    QDir().mkpath(xdgConfigHome);
    QDir().mkpath(xdgDataHome);
    QDir().mkpath(xdgCacheHome);
    qputenv("XDG_CONFIG_HOME", xdgConfigHome.toUtf8());
    qputenv("XDG_DATA_HOME", xdgDataHome.toUtf8());
    qputenv("XDG_CACHE_HOME", xdgCacheHome.toUtf8());

    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("LDM"));
    QCoreApplication::setApplicationName(QStringLiteral("ldm"));

    int fails = 0;
    auto check = [&](const char* name, bool cond, const QString& detail = QString()) {
        if (cond)
            printf("  PASS  %s\n", name);
        else {
            ++fails;
            printf("  FAIL  %s  %s\n", name, qPrintable(detail));
        }
        fflush(stdout);
    };

    const QString exePath = QStringLiteral("/opt/ldm/ldm");

    // 场景 1：旧配置 + 旧任务 + 旧临时文件，全部迁移并改写路径
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        writeConfig(p.oldPaths.configFile, p.oldPaths.tempDir, false, true,
                    QStringLiteral("/old/downloads"));
        QJsonArray tasks;
        QJsonObject a;
        a[QStringLiteral("id")] = QStringLiteral("a");
        a[QStringLiteral("url")] = QStringLiteral("http://x/a.bin");
        a[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/a.part");
        a[QStringLiteral("status")] = QStringLiteral("Downloading");
        a[QStringLiteral("totalSize")] = 1024;
        QJsonObject b;
        b[QStringLiteral("id")] = QStringLiteral("b");
        b[QStringLiteral("url")] = QStringLiteral("http://x/b.bin");
        b[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/b.part");
        b[QStringLiteral("status")] = QStringLiteral("Completed");
        tasks.append(a);
        tasks.append(b);
        writeTasks(p.oldPaths.tasksFile, tasks);
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/a.part"), "AAA");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/a.parts/seg0"), "SEG");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/b.part"), "BBB");

        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("1 配置迁移标记", r.configMigrated);
        check("1 任务迁移标记", r.tasksMigrated);
        check("1 临时文件复制标记", r.tempCopied);
        check("1 未触发自启", !r.autostartMigrated);
        check("1 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
        check("1 新配置 TempDirectory 改写",
              configValue(p.newPaths.configFile, QStringLiteral("TempDirectory")) == p.newPaths.tempDir,
              configValue(p.newPaths.configFile, QStringLiteral("TempDirectory")));
        check("1 新配置其他键保留",
              configValue(p.newPaths.configFile, QStringLiteral("DownloadDirectory"))
                  == QStringLiteral("/old/downloads"));
        const QJsonArray nt = readTasks(p.newPaths.tasksFile);
        check("1 新任务数量", nt.size() == 2, QString::number(nt.size()));
        if (nt.size() == 2) {
            const QJsonObject na = nt.at(0).toObject();
            const QJsonObject nb = nt.at(1).toObject();
            check("1 任务 A tempPath 改写",
                  na.value(QStringLiteral("tempPath")).toString()
                      == p.newPaths.tempDir + QStringLiteral("/a.part"),
                  na.value(QStringLiteral("tempPath")).toString());
            check("1 任务 B tempPath 改写",
                  nb.value(QStringLiteral("tempPath")).toString()
                      == p.newPaths.tempDir + QStringLiteral("/b.part"),
                  nb.value(QStringLiteral("tempPath")).toString());
            check("1 任务 A 其他字段保留",
                  na.value(QStringLiteral("id")).toString() == QStringLiteral("a")
                      && na.value(QStringLiteral("status")).toString() == QStringLiteral("Downloading")
                      && na.value(QStringLiteral("totalSize")).toInt() == 1024);
            check("1 任务 B 状态保留",
                  nb.value(QStringLiteral("status")).toString() == QStringLiteral("Completed"));
        }
        check("1 a.part 已复制",
              readAll(p.newPaths.tempDir + QStringLiteral("/a.part")) == QByteArray("AAA"));
        check("1 a.parts/seg0 已复制",
              readAll(p.newPaths.tempDir + QStringLiteral("/a.parts/seg0")) == QByteArray("SEG"));
        check("1 b.part 已复制",
              readAll(p.newPaths.tempDir + QStringLiteral("/b.part")) == QByteArray("BBB"));
        check("1 旧配置保留", QFileInfo::exists(p.oldPaths.configFile));
        check("1 旧任务保留", QFileInfo::exists(p.oldPaths.tasksFile));
        check("1 旧临时文件保留",
              QFileInfo::exists(p.oldPaths.tempDir + QStringLiteral("/a.part"))
                  && QFileInfo::exists(p.oldPaths.tempDir + QStringLiteral("/a.parts/seg0"))
                  && QFileInfo::exists(p.oldPaths.tempDir + QStringLiteral("/b.part")));
    }

    // 场景 2：旧配置不存在，仅有 tasks.json 与临时文件，按默认临时目录处理
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        QJsonArray tasks;
        QJsonObject x;
        x[QStringLiteral("id")] = QStringLiteral("x");
        x[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/x.part");
        tasks.append(x);
        writeTasks(p.oldPaths.tasksFile, tasks);
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/x.part"), "XXX");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/x.parts/seg0"), "S0");

        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("2 配置未迁移", !r.configMigrated);
        check("2 不创建新配置", !QFileInfo::exists(p.newPaths.configFile));
        check("2 任务迁移标记", r.tasksMigrated);
        check("2 临时文件复制标记", r.tempCopied);
        check("2 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
        const QJsonArray nt = readTasks(p.newPaths.tasksFile);
        check("2 任务数量", nt.size() == 1, QString::number(nt.size()));
        if (nt.size() == 1) {
            check("2 tempPath 按新默认目录改写",
                  nt.at(0).toObject().value(QStringLiteral("tempPath")).toString()
                      == p.newPaths.tempDir + QStringLiteral("/x.part"),
                  nt.at(0).toObject().value(QStringLiteral("tempPath")).toString());
        }
        check("2 x.part 已复制",
              readAll(p.newPaths.tempDir + QStringLiteral("/x.part")) == QByteArray("XXX"));
        check("2 x.parts/seg0 已复制",
              readAll(p.newPaths.tempDir + QStringLiteral("/x.parts/seg0")) == QByteArray("S0"));
    }

    // 场景 3：自定义 TempDirectory 保留，仅改写位于旧默认目录下的任务
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        const QString custom = tmp.path() + QStringLiteral("/custom-temp");
        writeConfig(p.oldPaths.configFile, custom, false);
        QJsonArray tasks;
        QJsonObject c;
        c[QStringLiteral("id")] = QStringLiteral("c");
        c[QStringLiteral("tempPath")] = custom + QStringLiteral("/c.part");
        QJsonObject d;
        d[QStringLiteral("id")] = QStringLiteral("d");
        d[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/d.part");
        tasks.append(c);
        tasks.append(d);
        writeTasks(p.oldPaths.tasksFile, tasks);
        writeTextFile(custom + QStringLiteral("/c.part"), "CCC");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/d.part"), "DDD");

        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("3 配置迁移标记", r.configMigrated);
        check("3 任务迁移标记", r.tasksMigrated);
        check("3 临时文件复制标记", r.tempCopied);
        check("3 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
        check("3 自定义 TempDirectory 保留",
              configValue(p.newPaths.configFile, QStringLiteral("TempDirectory")) == custom,
              configValue(p.newPaths.configFile, QStringLiteral("TempDirectory")));
        const QJsonArray nt = readTasks(p.newPaths.tasksFile);
        check("3 任务数量", nt.size() == 2, QString::number(nt.size()));
        if (nt.size() == 2) {
            check("3 自定义任务 C 不变",
                  nt.at(0).toObject().value(QStringLiteral("tempPath")).toString()
                      == custom + QStringLiteral("/c.part"));
            check("3 默认任务 D 改写",
                  nt.at(1).toObject().value(QStringLiteral("tempPath")).toString()
                      == p.newPaths.tempDir + QStringLiteral("/d.part"));
        }
        check("3 d.part 已复制",
              readAll(p.newPaths.tempDir + QStringLiteral("/d.part")) == QByteArray("DDD"));
        check("3 自定义目录文件未复制到新默认目录",
              !QFileInfo::exists(p.newPaths.tempDir + QStringLiteral("/c.part")));
    }

    // 场景 4：新配置已存在不覆盖，仍迁移缺失的新任务
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        writeConfig(p.oldPaths.configFile, p.oldPaths.tempDir, false, true,
                    QStringLiteral("/old/downloads"));
        const QString newCustom = tmp.path() + QStringLiteral("/new-custom");
        writeConfig(p.newPaths.configFile, newCustom, false, true,
                    QStringLiteral("/new/downloads"));
        QJsonArray tasks;
        QJsonObject a;
        a[QStringLiteral("id")] = QStringLiteral("a");
        a[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/a.part");
        tasks.append(a);
        writeTasks(p.oldPaths.tasksFile, tasks);
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/a.part"), "AAA");

        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("4 配置不迁移", !r.configMigrated);
        check("4 新配置 TempDirectory 未被覆盖",
              configValue(p.newPaths.configFile, QStringLiteral("TempDirectory")) == newCustom,
              configValue(p.newPaths.configFile, QStringLiteral("TempDirectory")));
        check("4 新配置 DownloadDirectory 未被覆盖",
              configValue(p.newPaths.configFile, QStringLiteral("DownloadDirectory"))
                  == QStringLiteral("/new/downloads"));
        check("4 任务仍迁移", r.tasksMigrated);
        check("4 临时文件仍复制", r.tempCopied);
        check("4 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
        const QJsonArray nt = readTasks(p.newPaths.tasksFile);
        check("4 新任务数量", nt.size() == 1, QString::number(nt.size()));
        if (nt.size() == 1) {
            check("4 tempPath 改写",
                  nt.at(0).toObject().value(QStringLiteral("tempPath")).toString()
                      == p.newPaths.tempDir + QStringLiteral("/a.part"));
        }
        check("4 a.part 已复制",
              readAll(p.newPaths.tempDir + QStringLiteral("/a.part")) == QByteArray("AAA"));
    }

    // 场景 5：新 tasks.json 已存在不覆盖；目标临时文件已存在且内容不同不覆盖
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        writeConfig(p.oldPaths.configFile, p.oldPaths.tempDir, false);
        QJsonArray oldTasks;
        QJsonObject oldTask;
        oldTask[QStringLiteral("id")] = QStringLiteral("old");
        oldTask[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/a.part");
        oldTasks.append(oldTask);
        writeTasks(p.oldPaths.tasksFile, oldTasks);
        QJsonArray newTasks;
        QJsonObject newTask;
        newTask[QStringLiteral("id")] = QStringLiteral("new");
        newTask[QStringLiteral("tempPath")] = p.newPaths.tempDir + QStringLiteral("/new.part");
        newTasks.append(newTask);
        writeTasks(p.newPaths.tasksFile, newTasks);
        const QByteArray newTasksBefore = readAll(p.newPaths.tasksFile);
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/a.part"), "OLD");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/b.part"), "BBB");
        writeTextFile(p.newPaths.tempDir + QStringLiteral("/a.part"), "NEW");

        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("5 新任务不被覆盖", !r.tasksMigrated);
        check("5 新任务内容不变", readAll(p.newPaths.tasksFile) == newTasksBefore);
        check("5 配置迁移仍进行", r.configMigrated);
        check("5 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
        check("5 已存在目标临时文件不覆盖",
              readAll(p.newPaths.tempDir + QStringLiteral("/a.part")) == QByteArray("NEW"),
              readAll(p.newPaths.tempDir + QStringLiteral("/a.part")));
        check("5 缺失临时文件补齐",
              readAll(p.newPaths.tempDir + QStringLiteral("/b.part")) == QByteArray("BBB"));
    }

    // 场景 6：开机自启迁移（旧入口文件存在 / 旧配置 AppAutoStart=true / 均无）
    {
        // 6a：旧自启文件存在
        setAutostartEnabled(false, exePath);
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        writeTextFile(p.oldPaths.autostartEntry,
                      "[Desktop Entry]\nType=Application\nExec=/old/neatdm-linux --minimized\n");
        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("6a 旧自启文件触发迁移", r.autostartMigrated);
        check("6a 新自启文件存在", QFileInfo::exists(autostartFilePath()), autostartFilePath());
        const QString content = QString::fromUtf8(readAll(autostartFilePath()));
        check("6a 新自启含当前 exe 与 --minimized",
              content.contains(exePath) && content.contains(QStringLiteral("--minimized")), content);
        check("6a 旧自启文件被删除", !QFileInfo::exists(p.oldPaths.autostartEntry));
        check("6a 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
    }
    {
        // 6b：旧入口不存在但旧配置 AppAutoStart=true
        setAutostartEnabled(false, exePath);
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        writeConfig(p.oldPaths.configFile, p.oldPaths.tempDir, true);
        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("6b 旧配置自启触发迁移", r.autostartMigrated);
        check("6b 新自启文件存在", QFileInfo::exists(autostartFilePath()), autostartFilePath());
        const QString content = QString::fromUtf8(readAll(autostartFilePath()));
        check("6b 新自启含当前 exe 与 --minimized",
              content.contains(exePath) && content.contains(QStringLiteral("--minimized")), content);
        check("6b 旧入口不存在", !QFileInfo::exists(p.oldPaths.autostartEntry));
        check("6b 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
    }
    {
        // 6c：旧入口不存在且旧配置未开启，不创建新自启
        setAutostartEnabled(false, exePath);
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("6c 未触发自启迁移", !r.autostartMigrated);
        check("6c 不创建新自启",
              !QFileInfo::exists(autostartFilePath()) && !isAutostartEnabled());
    }
    setAutostartEnabled(false, exePath);

    // 场景 7：连续调用两次结果稳定
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        writeConfig(p.oldPaths.configFile, p.oldPaths.tempDir, true);
        QJsonArray tasks;
        QJsonObject a;
        a[QStringLiteral("id")] = QStringLiteral("a");
        a[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/a.part");
        tasks.append(a);
        writeTasks(p.oldPaths.tasksFile, tasks);
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/a.part"), "AAA");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/a.parts/seg0"), "SEG");
        writeTextFile(p.oldPaths.autostartEntry,
                      "[Desktop Entry]\nType=Application\nExec=/old/neatdm-linux --minimized\n");

        Migration::Result r1 = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("7 首次配置迁移", r1.configMigrated);
        check("7 首次任务迁移", r1.tasksMigrated);
        check("7 首次临时文件复制", r1.tempCopied);
        check("7 首次自启迁移", r1.autostartMigrated);
        check("7 首次无警告", r1.warnings.isEmpty(), r1.warnings.join(QStringLiteral("; ")));

        const QByteArray cfgBefore = readAll(p.newPaths.configFile);
        const QByteArray tasksBefore = readAll(p.newPaths.tasksFile);
        const QByteArray tempBefore = readAll(p.newPaths.tempDir + QStringLiteral("/a.part"));
        const QByteArray autoBefore = readAll(autostartFilePath());

        Migration::Result r2 = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("7 第二次配置不重复", !r2.configMigrated);
        check("7 第二次任务不重复", !r2.tasksMigrated);
        check("7 第二次临时文件不重复", !r2.tempCopied);
        check("7 第二次自启不重复", !r2.autostartMigrated);
        check("7 第二次无警告", r2.warnings.isEmpty(), r2.warnings.join(QStringLiteral("; ")));
        check("7 新配置未变", readAll(p.newPaths.configFile) == cfgBefore);
        check("7 新任务未变", readAll(p.newPaths.tasksFile) == tasksBefore);
        check("7 临时文件未变", readAll(p.newPaths.tempDir + QStringLiteral("/a.part")) == tempBefore);
        check("7 新自启未变", readAll(autostartFilePath()) == autoBefore);
        check("7 新自启仍存在", QFileInfo::exists(autostartFilePath()));
        check("7 旧自启已删除", !QFileInfo::exists(p.oldPaths.autostartEntry));
        check("7 旧数据保留",
              QFileInfo::exists(p.oldPaths.configFile) && QFileInfo::exists(p.oldPaths.tasksFile)
                  && QFileInfo::exists(p.oldPaths.tempDir + QStringLiteral("/a.part")));
    }
    setAutostartEnabled(false, exePath);

    // 场景 8：新配置已关闭自启时，不因旧配置残留 AppAutoStart=true 而重新启用
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        writeConfig(p.oldPaths.configFile, p.oldPaths.tempDir, true);
        writeConfig(p.newPaths.configFile, p.newPaths.tempDir, 2);
        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("8 不重复启用自启", !r.autostartMigrated);
        check("8 不创建新自启",
              !QFileInfo::exists(autostartFilePath()) && !isAutostartEnabled());
    }

    // 场景 9：migrateIfNeeded() 按平台真实路径（NeatDM/neatdm-linux -> LDM/ldm）迁移
    {
        setAutostartEnabled(false, exePath);
        const QString oldConfig = xdgConfigHome + QStringLiteral("/NeatDM/neatdm-linux/config.ini");
        const QString oldTasks = xdgDataHome + QStringLiteral("/NeatDM/neatdm-linux/tasks.json");
        const QString oldTemp = xdgCacheHome + QStringLiteral("/NeatDM/neatdm-linux/temp");
        const QString oldAuto = xdgConfigHome + QStringLiteral("/autostart/neatdm-linux.desktop");
        const QString newConfig = xdgConfigHome + QStringLiteral("/LDM/ldm/config.ini");
        const QString newTasks = xdgDataHome + QStringLiteral("/LDM/ldm/tasks.json");
        const QString newTemp = xdgCacheHome + QStringLiteral("/LDM/ldm/temp");

        // 清理可能存在的目标，保证测试从干净状态开始
        QFile::remove(newConfig);
        QFile::remove(newTasks);
        QDir(newTemp).removeRecursively();

        writeConfig(oldConfig, oldTemp, true);
        QJsonArray tasks;
        QJsonObject a;
        a[QStringLiteral("id")] = QStringLiteral("a");
        a[QStringLiteral("tempPath")] = oldTemp + QStringLiteral("/a.part");
        a[QStringLiteral("status")] = QStringLiteral("Downloading");
        tasks.append(a);
        writeTasks(oldTasks, tasks);
        writeTextFile(oldTemp + QStringLiteral("/a.part"), "AAA");
        writeTextFile(oldTemp + QStringLiteral("/a.parts/seg0"), "SEG");
        writeTextFile(oldAuto,
                      "[Desktop Entry]\nType=Application\nExec=/old/neatdm-linux --minimized\n");

        Migration::Result r = Migration::migrateIfNeeded();
        check("9 配置迁移", r.configMigrated);
        check("9 任务迁移", r.tasksMigrated);
        check("9 临时文件复制", r.tempCopied);
        check("9 自启迁移", r.autostartMigrated);
        check("9 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
        check("9 org/app 恢复",
              QCoreApplication::organizationName() == QStringLiteral("LDM")
                  && QCoreApplication::applicationName() == QStringLiteral("ldm"));
        check("9 新配置 TempDirectory 改写",
              configValue(newConfig, QStringLiteral("TempDirectory")) == newTemp,
              configValue(newConfig, QStringLiteral("TempDirectory")));
        const QJsonArray nt = readTasks(newTasks);
        check("9 新任务数量", nt.size() == 1, QString::number(nt.size()));
        if (nt.size() == 1) {
            check("9 新任务 tempPath 改写",
                  nt.at(0).toObject().value(QStringLiteral("tempPath")).toString()
                      == newTemp + QStringLiteral("/a.part"),
                  nt.at(0).toObject().value(QStringLiteral("tempPath")).toString());
        }
        check("9 临时文件已复制",
              readAll(newTemp + QStringLiteral("/a.part")) == QByteArray("AAA")
                  && readAll(newTemp + QStringLiteral("/a.parts/seg0")) == QByteArray("SEG"));
        check("9 旧数据保留",
              QFileInfo::exists(oldConfig) && QFileInfo::exists(oldTasks)
                  && QFileInfo::exists(oldTemp + QStringLiteral("/a.part")));
        check("9 旧自启已删除", !QFileInfo::exists(oldAuto));
        check("9 新自启存在", QFileInfo::exists(autostartFilePath()), autostartFilePath());
        const QString autoContent = QString::fromUtf8(readAll(autostartFilePath()));
        check("9 新自启含当前程序路径与 --minimized",
              autoContent.contains(QCoreApplication::applicationFilePath())
                  && autoContent.contains(QStringLiteral("--minimized")),
              autoContent);

        Migration::Result r2 = Migration::migrateIfNeeded();
        check("9 第二次全部不重复",
              !r2.configMigrated && !r2.tasksMigrated && !r2.tempCopied && !r2.autostartMigrated);
        check("9 第二次无警告", r2.warnings.isEmpty(), r2.warnings.join(QStringLiteral("; ")));
        check("9 org/app 第二次恢复",
              QCoreApplication::organizationName() == QStringLiteral("LDM")
                  && QCoreApplication::applicationName() == QStringLiteral("ldm"));
        setAutostartEnabled(false, exePath);
    }

    // 场景 9b：Loofah 与 NeatDM 同时存在时，Loofah 优先且不覆盖；仅 Loofah 也可迁移
    {
        setAutostartEnabled(false, exePath);
        const QString ldmConfig = xdgConfigHome + QStringLiteral("/LDM/ldm/config.ini");
        const QString ldmTasks = xdgDataHome + QStringLiteral("/LDM/ldm/tasks.json");
        const QString ldmTemp = xdgCacheHome + QStringLiteral("/LDM/ldm/temp");
        const QString ldmAuto = xdgConfigHome + QStringLiteral("/autostart/ldm.desktop");
        // 清理场景 9 留下的真实路径数据
        QFile::remove(ldmConfig);
        QFile::remove(ldmTasks);
        QDir(ldmTemp).removeRecursively();
        QDir(xdgConfigHome + QStringLiteral("/NeatDM")).removeRecursively();
        QDir(xdgDataHome + QStringLiteral("/NeatDM")).removeRecursively();
        QDir(xdgCacheHome + QStringLiteral("/NeatDM")).removeRecursively();
        QFile::remove(xdgConfigHome + QStringLiteral("/autostart/neatdm-linux.desktop"));
        QFile::remove(ldmAuto);

        const QString loofahConfig = xdgConfigHome + QStringLiteral("/Loofah/loofah/config.ini");
        const QString loofahTasks = xdgDataHome + QStringLiteral("/Loofah/loofah/tasks.json");
        const QString loofahTemp = xdgCacheHome + QStringLiteral("/Loofah/loofah/temp");
        const QString loofahAuto = xdgConfigHome + QStringLiteral("/autostart/loofah.desktop");
        const QString neatConfig = xdgConfigHome + QStringLiteral("/NeatDM/neatdm-linux/config.ini");
        const QString neatTasks = xdgDataHome + QStringLiteral("/NeatDM/neatdm-linux/tasks.json");
        const QString neatTemp = xdgCacheHome + QStringLiteral("/NeatDM/neatdm-linux/temp");
        const QString neatAuto = xdgConfigHome + QStringLiteral("/autostart/neatdm-linux.desktop");

        writeConfig(loofahConfig, loofahTemp, true, true, QStringLiteral("/loofah/downloads"));
        writeConfig(neatConfig, neatTemp, false, true, QStringLiteral("/neatdm/downloads"));
        QJsonArray loofahTasksArr;
        QJsonObject la;
        la[QStringLiteral("id")] = QStringLiteral("loofah-a");
        la[QStringLiteral("tempPath")] = loofahTemp + QStringLiteral("/a.part");
        la[QStringLiteral("status")] = QStringLiteral("Downloading");
        loofahTasksArr.append(la);
        writeTasks(loofahTasks, loofahTasksArr);
        QJsonArray neatTasksArr;
        QJsonObject na;
        na[QStringLiteral("id")] = QStringLiteral("neatdm-a");
        na[QStringLiteral("tempPath")] = neatTemp + QStringLiteral("/a.part");
        neatTasksArr.append(na);
        writeTasks(neatTasks, neatTasksArr);
        writeTextFile(loofahTemp + QStringLiteral("/a.part"), "LOOFAH");
        writeTextFile(neatTemp + QStringLiteral("/a.part"), "NEATDM");
        writeTextFile(loofahAuto,
                      "[Desktop Entry]\nType=Application\nExec=/old/loofah --minimized\n");
        writeTextFile(neatAuto,
                      "[Desktop Entry]\nType=Application\nExec=/old/neatdm-linux --minimized\n");

        Migration::Result r = Migration::migrateIfNeeded();
        check("9b 配置迁移", r.configMigrated);
        check("9b 任务迁移", r.tasksMigrated);
        check("9b 临时文件复制", r.tempCopied);
        check("9b 自启迁移", r.autostartMigrated);
        check("9b 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
        check("9b Loofah 配置优先",
              configValue(ldmConfig, QStringLiteral("DownloadDirectory"))
                  == QStringLiteral("/loofah/downloads"),
              configValue(ldmConfig, QStringLiteral("DownloadDirectory")));
        check("9b 新配置 TempDirectory 改写",
              configValue(ldmConfig, QStringLiteral("TempDirectory")) == ldmTemp,
              configValue(ldmConfig, QStringLiteral("TempDirectory")));
        const QJsonArray nt = readTasks(ldmTasks);
        check("9b Loofah 任务优先", nt.size() == 1
                  && nt.at(0).toObject().value(QStringLiteral("id")).toString()
                         == QStringLiteral("loofah-a"),
              QString::number(nt.size()));
        if (nt.size() == 1) {
            check("9b 任务 tempPath 改写",
                  nt.at(0).toObject().value(QStringLiteral("tempPath")).toString()
                      == ldmTemp + QStringLiteral("/a.part"));
        }
        check("9b Loofah 临时文件优先",
              readAll(ldmTemp + QStringLiteral("/a.part")) == QByteArray("LOOFAH"),
              readAll(ldmTemp + QStringLiteral("/a.part")));
        check("9b Loofah 旧自启已删除", !QFileInfo::exists(loofahAuto));
        check("9b NeatDM 旧自启已删除", !QFileInfo::exists(neatAuto));
        check("9b 新自启存在", QFileInfo::exists(ldmAuto));
        const QString autoContent = QString::fromUtf8(readAll(ldmAuto));
        check("9b 新自启含当前程序路径",
              autoContent.contains(QCoreApplication::applicationFilePath())
                  && autoContent.contains(QStringLiteral("--minimized")),
              autoContent);
        check("9b 旧数据保留",
              QFileInfo::exists(loofahConfig) && QFileInfo::exists(loofahTasks)
                  && QFileInfo::exists(neatConfig) && QFileInfo::exists(neatTasks));
        setAutostartEnabled(false, exePath);
        QDir(xdgConfigHome + QStringLiteral("/Loofah")).removeRecursively();
        QDir(xdgDataHome + QStringLiteral("/Loofah")).removeRecursively();
        QDir(xdgCacheHome + QStringLiteral("/Loofah")).removeRecursively();
        QFile::remove(ldmAuto);
    }

    // 场景 10：稀疏临时文件迁移后保持稀疏，内容与大小一致
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        QJsonArray tasks;
        QJsonObject a;
        a[QStringLiteral("id")] = QStringLiteral("a");
        a[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/a.part");
        tasks.append(a);
        writeTasks(p.oldPaths.tasksFile, tasks);
        // 构造稀疏源文件：resize 到 4 MiB，仅在开头和结尾写入非零数据
        const qint64 sparseSize = 4 * 1024 * 1024;
        QDir().mkpath(p.oldPaths.tempDir);
        QFile sf(p.oldPaths.tempDir + QStringLiteral("/a.part"));
        const bool srcOk = sf.open(QIODevice::WriteOnly) && sf.resize(sparseSize)
                           && sf.seek(0) && sf.write("HEAD", 4) == 4
                           && sf.seek(sparseSize - 4) && sf.write("TAIL", 4) == 4;
        sf.close();
        check("10 稀疏源文件创建", srcOk);

        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("10 临时文件复制标记", r.tempCopied);
        check("10 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));

        const QString dst = p.newPaths.tempDir + QStringLiteral("/a.part");
        check("10 目标大小与源一致", QFileInfo(dst).size() == sparseSize,
              QString::number(QFileInfo(dst).size()));
        QFile df(dst);
        df.open(QIODevice::ReadOnly);
        check("10 头部数据一致", df.read(4) == QByteArray("HEAD"));
        check("10 尾部数据一致",
              df.seek(sparseSize - 4) && df.read(4) == QByteArray("TAIL"));
        check("10 中间为零",
              df.seek(sparseSize / 2) && df.read(4096) == QByteArray(4096, 0));
        df.close();
#if defined(Q_OS_LINUX)
        struct stat st;
        if (stat(QFile::encodeName(dst).constData(), &st) == 0) {
            // 实占应远小于文件大小（仅两端非零块）
            const qint64 allocated = qint64(st.st_blocks) * 512;
            check("10 目标保持稀疏（实占远小于大小）", allocated < sparseSize / 4,
                  QString::number(allocated));
        } else {
            check("10 目标保持稀疏（stat 失败）", false, QStringLiteral("stat 失败"));
        }
#endif
    }

    // 场景 11：首次复制失败后，后续启动从旧临时目录回填缺失文件（不覆盖已有文件）
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        QJsonArray tasks;
        QJsonObject a;
        a[QStringLiteral("id")] = QStringLiteral("a");
        a[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/a.part");
        tasks.append(a);
        QJsonObject b;
        b[QStringLiteral("id")] = QStringLiteral("b");
        b[QStringLiteral("tempPath")] = p.oldPaths.tempDir + QStringLiteral("/b.part");
        tasks.append(b);
        writeTasks(p.oldPaths.tasksFile, tasks);
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/a.part"), "AAA");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/a.parts/seg0"), "A0");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/b.part"), "BBB");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/b.parts/seg1"), "B1");
        // 不属于任何任务的旧临时文件，回填时不应被复制
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/orphan.part"), "ORPHAN");

        Migration::Result r1 = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("11 首次临时文件复制标记", r1.tempCopied);
        check("11 首次无警告", r1.warnings.isEmpty(), r1.warnings.join(QStringLiteral("; ")));
        check("11 孤立文件首次已复制",
              readAll(p.newPaths.tempDir + QStringLiteral("/orphan.part")) == QByteArray("ORPHAN"));

        // 模拟首次复制不完整：删除 b.part、b.parts/seg1、a.parts/seg0；a.part 已有且内容不同
        QFile::remove(p.newPaths.tempDir + QStringLiteral("/b.part"));
        QFile::remove(p.newPaths.tempDir + QStringLiteral("/b.parts/seg1"));
        QFile::remove(p.newPaths.tempDir + QStringLiteral("/a.parts/seg0"));
        QFile::remove(p.newPaths.tempDir + QStringLiteral("/orphan.part"));
        writeTextFile(p.newPaths.tempDir + QStringLiteral("/a.part"), "NEW");

        Migration::Result r2 = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("11 回填标记 tempCopied", r2.tempCopied);
        check("11 回填不重复迁移配置/任务", !r2.configMigrated && !r2.tasksMigrated);
        check("11 回填无警告", r2.warnings.isEmpty(), r2.warnings.join(QStringLiteral("; ")));
        check("11 b.part 已回填",
              readAll(p.newPaths.tempDir + QStringLiteral("/b.part")) == QByteArray("BBB"));
        check("11 b.parts/seg1 已回填",
              readAll(p.newPaths.tempDir + QStringLiteral("/b.parts/seg1")) == QByteArray("B1"));
        check("11 a.parts/seg0 已回填",
              readAll(p.newPaths.tempDir + QStringLiteral("/a.parts/seg0")) == QByteArray("A0"));
        check("11 已有文件不被覆盖",
              readAll(p.newPaths.tempDir + QStringLiteral("/a.part")) == QByteArray("NEW"));
        check("11 非任务文件不回填",
              !QFileInfo::exists(p.newPaths.tempDir + QStringLiteral("/orphan.part")));
        check("11 旧临时文件保留",
              QFileInfo::exists(p.oldPaths.tempDir + QStringLiteral("/b.part")));

        Migration::Result r3 = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("11 第三次无文件可回填", !r3.tempCopied);
        check("11 第三次无警告", r3.warnings.isEmpty(), r3.warnings.join(QStringLiteral("; ")));

        // 新临时目录整体被清空/删除：回填时应自动补建父目录
        QDir(p.newPaths.tempDir).removeRecursively();
        Migration::Result r4 = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("11 新临时目录被删后仍能回填", r4.tempCopied);
        check("11 回填自动创建父目录", QFileInfo::exists(p.newPaths.tempDir + QStringLiteral("/b.part")));
        check("11 回填父目录无警告", r4.warnings.isEmpty(), r4.warnings.join(QStringLiteral("; ")));
    }

    // 场景 13：已完成任务不回填过期临时文件；无旧文件的新任务不产生警告
    {
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        QJsonArray tasks;
        QJsonObject done;
        done[QStringLiteral("id")] = QStringLiteral("done");
        done[QStringLiteral("status")] = QStringLiteral("completed");
        done[QStringLiteral("tempPath")] = p.newPaths.tempDir + QStringLiteral("/done.part");
        tasks.append(done);
        // LDM 中新建、尚未开始下载的任务：旧目录中没有对应文件
        QJsonObject fresh;
        fresh[QStringLiteral("id")] = QStringLiteral("fresh");
        fresh[QStringLiteral("status")] = QStringLiteral("queued");
        fresh[QStringLiteral("tempPath")] = p.newPaths.tempDir + QStringLiteral("/fresh.part");
        tasks.append(fresh);
        writeTasks(p.newPaths.tasksFile, tasks);
        // 旧目录中残留已完成任务的过期数据（下载完成时临时文件已改名移走）
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/done.part"), "STALE");
        writeTextFile(p.oldPaths.tempDir + QStringLiteral("/done.parts/seg0"), "STALE0");

        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("13 已完成任务不回填", !r.tempCopied);
        check("13 过期主文件未被复制",
              !QFileInfo::exists(p.newPaths.tempDir + QStringLiteral("/done.part")));
        check("13 过期分片目录未被复制",
              !QFileInfo::exists(p.newPaths.tempDir + QStringLiteral("/done.parts")));
        check("13 无旧文件的新任务不产生警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
    }

    // 场景 12：新配置 AppAutoStart=false 时，旧自启入口残留也不写入新自启，仅删除旧入口
    {
        setAutostartEnabled(false, exePath);
        QTemporaryDir tmp;
        PathSet p = makePathSet(tmp.path());
        writeConfig(p.oldPaths.configFile, p.oldPaths.tempDir, true);
        writeConfig(p.newPaths.configFile, p.newPaths.tempDir, 2);
        writeTextFile(p.oldPaths.autostartEntry,
                      "[Desktop Entry]\nType=Application\nExec=/old/neatdm-linux --minimized\n");

        Migration::Result r = Migration::migrateLegacyData(p.oldPaths, p.newPaths, exePath);
        check("12 不写入新自启", !r.autostartMigrated);
        check("12 新自启文件不存在",
              !QFileInfo::exists(autostartFilePath()) && !isAutostartEnabled());
        check("12 旧自启文件被删除", !QFileInfo::exists(p.oldPaths.autostartEntry));
        check("12 无警告", r.warnings.isEmpty(), r.warnings.join(QStringLiteral("; ")));
        check("12 新配置未被覆盖",
              configValue(p.newPaths.configFile, QStringLiteral("TempDirectory")) == p.newPaths.tempDir);
    }
    setAutostartEnabled(false, exePath);

    printf("结果: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
