# ============================================================
# Modbus RTU 协议解析器 - Qt 项目配置
# 推荐 Qt 版本: 5.13.2 (兼容 5.9.0 - 5.15.x)
# ============================================================

# ════════════════════════════════════════════════════════════
# Qt 版本检查（警告但不阻止编译）
# ════════════════════════════════════════════════════════════
# 
# 推荐版本: Qt 5.13.2
# 兼容范围: Qt 5.9.0 - 5.15.x
# 
# 构建建议:
# • 优先使用 Qt 5.13.2
# • 其他 Qt 5.x 版本可编译运行，但可能有细微差异
# ════════════════════════════════════════════════════════════

# 版本检查: 要求 Qt 5.x
lessThan(QT_MAJOR_VERSION, 5) {
    error("本项目需要 Qt 5.x 版本")
}
greaterThan(QT_MAJOR_VERSION, 5) {
    warning("本项目推荐使用 Qt 5.13.2，当前为 Qt 6.x，可能存在兼容性问题")
}
equals(QT_MAJOR_VERSION, 5):lessThan(QT_MINOR_VERSION, 9) {
    warning("本项目推荐使用 Qt 5.13.2，当前版本较低，建议升级")
}

# 推荐版本提示
equals(QT_MAJOR_VERSION, 5):!equals(QT_MINOR_VERSION, 13) {
    message("提示: 本项目推荐使用 Qt 5.13.2 编译")
}

QT       += core gui widgets serialport
TARGET    = modbus-parser
TEMPLATE  = app

# C++ 标准
CONFIG   += c++14

# macOS 特定配置: 修复 C++ 标准库头文件路径
macx {
    CONFIG += sdk_no_version_check
    QMAKE_CXXFLAGS += -isysroot /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
    INCLUDEPATH += /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1
}

SOURCES += \
    src/main.cpp \
    src/mainwindow.cpp \
    src/serialworker.cpp \
    src/modbusparser.cpp \
    src/registerconfig.cpp

HEADERS += \
    src/mainwindow.h \
    src/serialworker.h \
    src/modbusparser.h \
    src/registerconfig.h

RESOURCES += \
    resources/resources.qrc
