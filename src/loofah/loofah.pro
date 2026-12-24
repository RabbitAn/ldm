QT += core gui widgets network concurrent svg
unix:!macx: QT += dbus
CONFIG += c++17
TARGET = loofah
TEMPLATE = app
DESTDIR = $$PWD/build

INCLUDEPATH += $$PWD/src

SOURCES += \
    src/main.cpp \
    src/core/settings.cpp \
    src/core/autostart.cpp \
    src/core/migration.cpp \
    src/core/downloadtask.cpp \
    src/core/aes128.cpp \
    src/core/hashutils.cpp \
    src/core/urlutils.cpp \
    src/core/ratelimiter.cpp \
    src/core/networker.cpp \
    src/core/downloadmanager.cpp \
    src/core/hlsrunner.cpp \
    src/core/notifier.cpp \
    src/ext/websocketserver.cpp \
    src/ui/downloadmodel.cpp \
    src/ui/mainwindow.cpp \
    src/ui/adddialog.cpp \
    src/ui/settingsdialog.cpp \
    src/ui/theme.cpp \
    src/ui/trayicon.cpp

HEADERS += \
    src/core/downloadrequest.h \
    src/core/downloadtask.h \
    src/core/aes128.h \
    src/core/hashutils.h \
    src/core/settings.h \
    src/core/autostart.h \
    src/core/migration.h \
    src/core/urlutils.h \
    src/core/ratelimiter.h \
    src/core/networker.h \
    src/core/downloadmanager.h \
    src/core/hlsrunner.h \
    src/core/notifier.h \
    src/ext/websocketserver.h \
    src/ui/downloadmodel.h \
    src/ui/mainwindow.h \
    src/ui/adddialog.h \
    src/ui/settingsdialog.h \
    src/ui/theme.h \
    src/ui/trayicon.h

RESOURCES += resources/resources.qrc

win32: RC_ICONS = resources/loofah.ico
macx {
    CONFIG += app_bundle
    ICON = resources/loofah.icns
    QMAKE_INFO_PLIST = resources/Info.plist
}

!msvc: QMAKE_CXXFLAGS += -Wall -Wextra
msvc {
    # 源码为无 BOM 的 UTF-8，强制 MSVC 以 UTF-8 解析源码与执行字符集，避免中文 QStringLiteral 乱码
    QMAKE_CXXFLAGS += /utf-8
    QMAKE_CFLAGS += /utf-8
}
