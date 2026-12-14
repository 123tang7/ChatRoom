QT += widgets network

CONFIG += c++17

TEMPLATE = app
TARGET = server

# 本工程的界面全部用代码构建，不再使用 .ui 文件与翻译文件
SOURCES += \
    main.cpp \
    mainwindow.cpp \
    chatserver.cpp \
    clienttask.cpp

HEADERS += \
    mainwindow.h \
    chatserver.h \
    clienttask.h

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
