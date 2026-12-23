#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <cstdio>
#include "core/autostart.h"
#include "core/settings.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("NeatDM");
    QCoreApplication::setApplicationName("neatdm-linux");
    int fails = 0;
    auto check = [&](const char* n, bool c, const QString& d = QString()) {
        if (c) printf("  PASS  %s\n", n);
        else { ++fails; printf("  FAIL  %s  %s\n", n, qPrintable(d)); }
        fflush(stdout);
    };
    const QString exe = "/opt/test/neatdm-linux";
    check("默认未启用", !isAutostartEnabled());
    check("启用写入成功", setAutostartEnabled(true, exe));
    QFile f(autostartFilePath());
    check("自启文件存在", f.exists(), autostartFilePath());
    check("isAutostartEnabled 回显", isAutostartEnabled());
    if (f.open(QIODevice::ReadOnly)) {
        const QString c = QString::fromUtf8(f.readAll());
        check("Exec 行", c.contains(QStringLiteral("Exec=\"/opt/test/neatdm-linux\" --minimized")), c);
        check("Type 行", c.contains("Type=Application"));
        check("X-GNOME 行", c.contains("X-GNOME-Autostart-enabled=true"));
    }
    check("关闭删除成功", setAutostartEnabled(false, exe));
    check("删除后文件不存在", !QFile::exists(autostartFilePath()));
    check("删除后回显 false", !isAutostartEnabled());

    // Settings AppAutoStart 读写
    Settings& st = Settings::instance();
    st.autoStart = true;
    st.save();
    st.autoStart = false;
    st.load();
    check("Settings 读取 AppAutoStart=true", st.autoStart);
    printf("结果: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
