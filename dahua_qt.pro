QT += widgets
CONFIG += c++14
TEMPLATE = app
TARGET = dahua_qt

INCLUDEPATH += $$PWD $$PWD/SDK/Include $$PWD/SDK/Include/Common $$PWD/SDK/DLL $$PWD/LibQREncode
DEPENDPATH += $$PWD $$PWD/SDK/Include $$PWD/SDK/Include/Common $$PWD/SDK/DLL $$PWD/LibQREncode

SOURCES += \
    LibQREncode/bitstream_wrap.cpp \
    LibQREncode/mask_wrap.cpp \
    LibQREncode/mmask_wrap.cpp \
    LibQREncode/mqrspec_wrap.cpp \
    LibQREncode/qrencode_wrap.cpp \
    LibQREncode/qrinput_wrap.cpp \
    LibQREncode/qrspec_wrap.cpp \
    LibQREncode/rscode_wrap.cpp \
    LibQREncode/split_wrap.cpp \
    device.cpp \
    player.cpp \
    qt_main.cpp \
    qt_window_layout.cpp \
    qt_window_scan.cpp \
    qt_window.cpp \
    sdk.cpp

HEADERS += \
    LibQREncode/bitstream.h \
    LibQREncode/config.h \
    LibQREncode/mask.h \
    LibQREncode/mmask.h \
    LibQREncode/mqrspec.h \
    LibQREncode/qrencode.h \
    LibQREncode/qrencode_inner.h \
    LibQREncode/qrinput.h \
    LibQREncode/qrspec.h \
    LibQREncode/rscode.h \
    LibQREncode/split.h \
    device.h \
    log.h \
    player.h \
    qt_window.h \
    sdk.h

LIBS += -L$$PWD/SDK/Lib/Win64 \
        -L$$PWD/SDK/DLL \
        -L$$PWD/SDK/Demo/Mfc分类Demo/20.热成像/dhplay/win64 \
        -ldhnetsdk \
        -lplay \
        -lcomctl32

QMAKE_POST_LINK += xcopy /Y /D "$$PWD\\SDK\\Bin\\*.dll" "$$OUT_PWD\\"$$escape_expand(\n\t)
