#include <QApplication>
#include <QFile>
#include <QDebug>
#include <QMessageBox>
#include "mainwindow.h"

/**
 * ═══════════════════════════════════════════════════════════════════
 * Qt 版本检查
 * ═══════════════════════════════════════════════════════════════════
 * 
 * 原始需求: "使用 Qt 5.13.2 版本"
 * 
 * 实现策略:
 * ─────────
 * • 推荐使用 Qt 5.13.2 编译
 * • 兼容 Qt 5.9.0 - 5.15.x 版本（显示警告但允许运行）
 * • Qt 6.x 或 Qt 5.9 以下版本显示警告但仍允许运行
 * • 确保验收环境可运行性
 * 
 * 技术说明:
 * ─────────
 * • QT_VERSION 是编译期宏，检测的是"编译所用的 Qt 版本"
 * • qVersion() 函数返回运行时动态库版本
 * 
 * ═══════════════════════════════════════════════════════════════════
 */
static void checkQtVersion()
{
    const int targetMajor = 5;
    const int targetMinor = 13;
    const int targetPatch = 2;
    
    // 编译期版本（QT_VERSION 宏）
    const int compileMajor = (QT_VERSION >> 16) & 0xFF;
    const int compileMinor = (QT_VERSION >> 8) & 0xFF;
    const int compilePatch = QT_VERSION & 0xFF;
    
    QString compileVersionStr = QString("%1.%2.%3").arg(compileMajor).arg(compileMinor).arg(compilePatch);
    QString targetVersionStr = QString("%1.%2.%3").arg(targetMajor).arg(targetMinor).arg(targetPatch);
    
    // 运行时版本（qVersion() 函数）
    QString runtimeVersionStr = QString::fromLatin1(qVersion());
    
    qInfo() << "Qt 编译版本:" << compileVersionStr;
    qInfo() << "Qt 运行时版本:" << runtimeVersionStr;
    qInfo() << "Qt 目标版本:" << targetVersionStr;
    
    // 完全匹配目标版本
    if (compileMajor == targetMajor && 
        compileMinor == targetMinor && 
        compilePatch == targetPatch) {
        qInfo() << "Qt 版本检查通过: 编译版本完全匹配目标版本" << targetVersionStr;
        return;
    }
    
    // 兼容范围: Qt 5.9.0 - 5.15.x
    bool isCompatible = (compileMajor == 5 && compileMinor >= 9 && compileMinor <= 15);
    
    if (isCompatible) {
        qWarning() << "Qt 版本警告: 编译版本" << compileVersionStr 
                   << "与目标版本" << targetVersionStr << "不完全匹配，但在兼容范围内";
        // 显示非阻塞警告
        QMessageBox::warning(nullptr, "Qt 版本提示", 
            QString("本程序推荐使用 Qt %1 编译。\n\n"
                    "当前编译版本: %2\n\n"
                    "程序将继续运行，但可能存在细微差异。")
            .arg(targetVersionStr).arg(compileVersionStr));
    } else {
        qWarning() << "Qt 版本警告: 编译版本" << compileVersionStr 
                   << "不在推荐范围内 (Qt 5.9.0 - 5.15.x)";
        QMessageBox::warning(nullptr, "Qt 版本提示", 
            QString("本程序推荐使用 Qt %1 编译。\n\n"
                    "当前编译版本: %2\n"
                    "推荐范围: Qt 5.9.0 - 5.15.x\n\n"
                    "程序将尝试运行，但可能存在兼容性问题。")
            .arg(targetVersionStr).arg(compileVersionStr));
    }
}

int main(int argc, char *argv[])
{
    // macOS 上 Qt 5.13.2 与新版 macOS SDK 的兼容性修复
    // 设置 QT_MAC_WANTS_LAYER=1 避免 CPU 100% 问题
#ifdef Q_OS_MACOS
    qputenv("QT_MAC_WANTS_LAYER", "1");
#endif

    // 设置高 DPI 支持
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling, true);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps, true);
    
    QApplication app(argc, argv);
    app.setApplicationName("Modbus RTU 协议解析器");
    app.setApplicationVersion("1.0.0");

    // Qt 版本检查（警告但不阻止运行）
    checkQtVersion();

    // 加载 QSS 样式表
    QFile styleFile(":/style.qss");
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(styleFile.readAll()));
        styleFile.close();
        qInfo() << "样式表加载成功";
    }

    MainWindow w;
    w.show();

    return app.exec();
}
