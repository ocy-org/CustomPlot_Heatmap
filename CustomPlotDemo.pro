QT       += core gui printsupport

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    heatmapwidget.cpp \
    main.cpp \
    mainwindow.cpp \
    pressuremodel.cpp \
    qcustomplot.cpp

HEADERS += \
    colormap_defs.h \
    heatmapwidget.h \
    mainwindow.h \
    pressuremodel.h \
    qcustomplot.h



# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

win32: LIBS += -LD:/qtcore/3rd/build-qwt-Release/lib/ -lqwt

INCLUDEPATH += D:/qtcore/3rd/qwt-6.3.0/src
DEPENDPATH += D:/qtcore/3rd/build-qwt-Release
DEFINES     += QWT_DLL
win32:!win32-g++: PRE_TARGETDEPS += D:/qtcore/3rd/build-qwt-Release/lib/qwt.lib
else:win32-g++: PRE_TARGETDEPS += D:/qtcore/3rd/build-qwt-Release/lib/libqwt.a

FORMS += \
    mainwindow.ui
