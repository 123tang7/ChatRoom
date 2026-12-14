QT += widgets network

CONFIG += c++17

TEMPLATE = app
TARGET = client

# 本工程的界面全部用代码构建，不再使用 .ui 文件与翻译文件
SOURCES += \
    main.cpp \
    mainwindow.cpp \
    chatworker.cpp

HEADERS += \
    mainwindow.h \
    chatworker.h

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
