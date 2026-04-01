#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QThread>
#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QTableWidget>
#include <QTextEdit>
#include <QGroupBox>
#include <QTabWidget>
#include <QSerialPortInfo>

#include "serialworker.h"
#include "modbusparser.h"
#include "registerconfig.h"

/**
 * @brief 主窗口
 * 
 * ┌─────────────────────────────────────────────────────────────────┐
 * │  线程职责划分                                                   │
 * ├─────────────────────────────────────────────────────────────────┤
 * │  主线程 (MainWindow)                子线程 (SerialWorker)       │
 * │  ────────────────────               ─────────────────────       │
 * │  • UI 交互                          • QSerialPort 对象          │
 * │  • 通过信号触发串口操作             • 串口打开/关闭             │
 * │  • ModbusParser (协议解析)          • readyRead + readAll       │
 * │  • RegisterConfig (配置管理)        • 记录接收时间戳            │
 * │                                     • 数据发送                  │
 * └─────────────────────────────────────────────────────────────────┘
 * 
 * 题目要求: "创建子线程只负责接收原始数据；主线程从接收的原始数据进行拆包解析"
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    // 串口操作（通过信号触发子线程执行）
    void onOpenPort();
    void onClosePort();
    void onRefreshPorts();
    
    // 子线程串口操作结果回调
    void onPortOpened(bool success, const QString &message);
    void onPortClosed();
    void onDataSent(qint64 bytesWritten);
    void onSerialError(const QString &errorString);

    // 数据解析
    void onFrameParsed(const ModbusFrame &frame);
    void onLogMessage(const QString &msg);

    // 寄存器配置
    void onAddRegConfig();
    void onRemoveRegConfig();
    void onSaveRegConfig();
    void onLoadRegConfig();

    // 发送（通过信号触发子线程执行）
    void onSendData();
    void onSendPreset();

    // 清空
    void onClearLog();
    void onClearFrames();

    // 模拟测试
    void onSimulateTest();

private:
    void setupUI();
    void setupConnections();
    void refreshPortList();
    void updateRegConfigTable();
    void showStatusMessage(const QString &msg, bool isError = false);
    void updateStats();

    // --- UI 组件 ---
    // 串口配置区
    QComboBox   *m_cmbPort;
    QComboBox   *m_cmbBaudRate;
    QComboBox   *m_cmbDataBits;
    QComboBox   *m_cmbParity;
    QComboBox   *m_cmbStopBits;
    QComboBox   *m_cmbFlowControl;
    QPushButton *m_btnOpen;
    QPushButton *m_btnClose;
    QPushButton *m_btnRefresh;
    QLabel      *m_lblPortStatus;

    // 寄存器配置区
    QSpinBox       *m_spnRegAddr;
    QLineEdit      *m_edtRegName;
    QComboBox      *m_cmbRegType;
    QDoubleSpinBox *m_spnDivisor;
    QSpinBox       *m_spnStrLen;
    QLineEdit      *m_edtRegUnit;
    QPushButton    *m_btnAddReg;
    QPushButton    *m_btnRemoveReg;
    QPushButton    *m_btnSaveConfig;
    QPushButton    *m_btnLoadConfig;
    QTableWidget   *m_tblRegConfig;

    // 数据显示区
    QTableWidget *m_tblFrames;
    QTextEdit    *m_txtRawLog;
    QLabel       *m_lblError;
    QLabel       *m_lblStats;

    // 发送区
    QLineEdit   *m_edtSendHex;
    QPushButton *m_btnSend;
    QComboBox   *m_cmbPreset;
    QPushButton *m_btnSendPreset;
    QPushButton *m_btnSimulate;
    QSpinBox    *m_spnSlaveAddr;
    QSpinBox    *m_spnFuncCode;
    QSpinBox    *m_spnStartReg;
    QSpinBox    *m_spnRegCount;

    // 状态栏
    QLabel *m_lblStatusBar;

    // --- 核心对象 ---
    // 子线程（负责串口数据接收）
    QThread        *m_workerThread;
    SerialWorker   *m_serialWorker;
    
    // 协议解析（主线程）
    ModbusParser   *m_modbusParser;
    RegisterConfig *m_regConfig;

    // 统计计数
    int m_frameCount;
    int m_validCount;
    int m_crcErrorCount;
    int m_formatErrorCount;
    int m_addrErrorCount;
    
    // 串口状态
    bool m_portOpen;
};

#endif // MAINWINDOW_H
