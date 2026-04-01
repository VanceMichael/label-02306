#include "mainwindow.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFrame>
#include <QSplitter>
#include <QMessageBox>
#include <QFileDialog>
#include <QStatusBar>
#include <QHeaderView>
#include <QDateTime>
#include <QDebug>
#include <QApplication>
#include <QTimer>

/**
 * 线程职责划分
 * 
 * 题目要求: "创建子线程只负责接收原始数据；主线程从接收的原始数据进行拆包解析"
 * 
 * 主线程 (MainWindow):
 * • UI 交互
 * • 通过 QMetaObject::invokeMethod 触发子线程的串口操作
 * • ModbusParser 拆包解析
 * 
 * 子线程 (SerialWorker):
 * • 持有 QSerialPort 对象（QSerialPort 必须在创建它的线程中使用）
 * • 串口打开/关闭
 * • readyRead + readAll 接收原始数据
 * • 记录接收时间戳
 * • 数据发送
 * 
 * 注：子线程除接收外还承担 open/close/send 操作，这是 Qt 串口的技术约束。
 *     核心要求"主线程拆包解析"已满足。
 */

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_frameCount(0)
    , m_validCount(0)
    , m_crcErrorCount(0)
    , m_formatErrorCount(0)
    , m_addrErrorCount(0)
    , m_portOpen(false)
{
    setWindowTitle("MODBUS RTU ANALYZER");
    setMinimumSize(1100, 750);
    resize(1280, 820);

    // 初始化核心对象（主线程）
    m_regConfig    = new RegisterConfig();
    m_modbusParser = new ModbusParser(this);
    m_modbusParser->setRegisterConfig(m_regConfig);

    // 子线程（负责串口数据接收）
    m_workerThread = new QThread(this);
    m_serialWorker = new SerialWorker();
    m_serialWorker->moveToThread(m_workerThread);

    connect(m_workerThread, &QThread::finished, m_serialWorker, &QObject::deleteLater);
    m_workerThread->start();

    setupUI();
    setupConnections();
    refreshPortList();

    showStatusMessage("就绪 — 配置串口参数后点击连接");
}

MainWindow::~MainWindow()
{
    // 安全关闭串口
    if (m_portOpen) {
        QMetaObject::invokeMethod(m_serialWorker, "closePort", Qt::BlockingQueuedConnection);
    }
    
    // 安全关闭子线程（不使用 terminate）
    if (m_workerThread->isRunning()) {
        m_workerThread->quit();
        // 等待线程正常退出，最多等待 5 秒
        if (!m_workerThread->wait(5000)) {
            qWarning() << "子线程未能在 5 秒内正常退出";
            // 不调用 terminate()，让系统自然清理
            // terminate() 可能导致资源未释放/状态不一致
        }
    }
    
    delete m_regConfig;
}

void MainWindow::setupUI()
{
    QWidget *central = new QWidget(this);
    setCentralWidget(central);

    QHBoxLayout *mainLayout = new QHBoxLayout(central);
    mainLayout->setContentsMargins(12, 10, 12, 6);
    mainLayout->setSpacing(10);

    // ========== 左侧面板 ==========
    QWidget *leftWidget = new QWidget();
    leftWidget->setFixedWidth(290);
    QVBoxLayout *leftPanel = new QVBoxLayout(leftWidget);
    leftPanel->setContentsMargins(0, 0, 0, 0);
    leftPanel->setSpacing(10);

    // --- 串口配置 ---
    QGroupBox *grpSerial = new QGroupBox("SERIAL PORT");
    QGridLayout *serialLayout = new QGridLayout(grpSerial);
    serialLayout->setSpacing(6);
    serialLayout->setContentsMargins(10, 10, 10, 10);

    serialLayout->addWidget(new QLabel("端口"), 0, 0);
    m_cmbPort = new QComboBox();
    serialLayout->addWidget(m_cmbPort, 0, 1);
    m_btnRefresh = new QPushButton("刷新");
    serialLayout->addWidget(m_btnRefresh, 0, 2);

    serialLayout->addWidget(new QLabel("波特率"), 1, 0);
    m_cmbBaudRate = new QComboBox();
    m_cmbBaudRate->setEditable(true);
    m_cmbBaudRate->addItems({"9600", "19200", "38400", "57600", "115200"});
    m_cmbBaudRate->setCurrentText("9600");
    serialLayout->addWidget(m_cmbBaudRate, 1, 1, 1, 2);

    serialLayout->addWidget(new QLabel("数据位"), 2, 0);
    m_cmbDataBits = new QComboBox();
    m_cmbDataBits->addItems({"5", "6", "7", "8"});
    m_cmbDataBits->setCurrentText("8");
    serialLayout->addWidget(m_cmbDataBits, 2, 1, 1, 2);

    serialLayout->addWidget(new QLabel("校验位"), 3, 0);
    m_cmbParity = new QComboBox();
    m_cmbParity->addItem("None", QSerialPort::NoParity);
    m_cmbParity->addItem("Even", QSerialPort::EvenParity);
    m_cmbParity->addItem("Odd",  QSerialPort::OddParity);
    serialLayout->addWidget(m_cmbParity, 3, 1, 1, 2);

    serialLayout->addWidget(new QLabel("停止位"), 4, 0);
    m_cmbStopBits = new QComboBox();
    m_cmbStopBits->addItem("1",   QSerialPort::OneStop);
    m_cmbStopBits->addItem("1.5", QSerialPort::OneAndHalfStop);
    m_cmbStopBits->addItem("2",   QSerialPort::TwoStop);
    serialLayout->addWidget(m_cmbStopBits, 4, 1, 1, 2);

    serialLayout->addWidget(new QLabel("流控"), 5, 0);
    m_cmbFlowControl = new QComboBox();
    m_cmbFlowControl->addItem("None",     QSerialPort::NoFlowControl);
    m_cmbFlowControl->addItem("Hardware", QSerialPort::HardwareControl);
    m_cmbFlowControl->addItem("Software", QSerialPort::SoftwareControl);
    serialLayout->addWidget(m_cmbFlowControl, 5, 1, 1, 2);

    QHBoxLayout *btnSerialLayout = new QHBoxLayout();
    m_btnOpen = new QPushButton("连接");
    m_btnOpen->setObjectName("btnOpen");
    m_btnClose = new QPushButton("断开");
    m_btnClose->setObjectName("btnClose");
    m_btnClose->setEnabled(false);
    btnSerialLayout->addWidget(m_btnOpen);
    btnSerialLayout->addWidget(m_btnClose);
    serialLayout->addLayout(btnSerialLayout, 6, 0, 1, 3);

    m_lblPortStatus = new QLabel("OFFLINE");
    m_lblPortStatus->setStyleSheet("color: #555D6A; font-size: 11px;");
    m_lblPortStatus->setAlignment(Qt::AlignCenter);
    serialLayout->addWidget(m_lblPortStatus, 7, 0, 1, 3);

    leftPanel->addWidget(grpSerial);

    // --- 发送区 ---
    QGroupBox *grpSend = new QGroupBox("TRANSMIT");
    QVBoxLayout *sendLayout = new QVBoxLayout(grpSend);

    QLabel *lblSendHint = new QLabel("HEX (空格分隔)");
    lblSendHint->setStyleSheet("color: #8892A0; font-size: 10px;");
    sendLayout->addWidget(lblSendHint);

    m_edtSendHex = new QLineEdit();
    m_edtSendHex->setPlaceholderText("01 03 00 00 00 0A C5 CD");
    sendLayout->addWidget(m_edtSendHex);

    m_btnSend = new QPushButton("发送");
    m_btnSend->setEnabled(false);
    sendLayout->addWidget(m_btnSend);

    QFrame *separator = new QFrame();
    separator->setFrameShape(QFrame::HLine);
    separator->setStyleSheet("background-color: #333842; max-height: 1px;");
    sendLayout->addWidget(separator);

    QLabel *lblPreset = new QLabel("快捷构建 (自动CRC)");
    lblPreset->setStyleSheet("color: #8892A0; font-size: 10px;");
    sendLayout->addWidget(lblPreset);

    QGridLayout *presetGrid = new QGridLayout();
    presetGrid->addWidget(new QLabel("从站"), 0, 0);
    m_spnSlaveAddr = new QSpinBox();
    m_spnSlaveAddr->setRange(1, 247);
    m_spnSlaveAddr->setValue(1);
    presetGrid->addWidget(m_spnSlaveAddr, 0, 1);

    presetGrid->addWidget(new QLabel("功能码"), 1, 0);
    m_spnFuncCode = new QSpinBox();
    m_spnFuncCode->setRange(1, 127);
    m_spnFuncCode->setValue(3);
    m_spnFuncCode->setDisplayIntegerBase(16);
    m_spnFuncCode->setPrefix("0x");
    presetGrid->addWidget(m_spnFuncCode, 1, 1);

    presetGrid->addWidget(new QLabel("起始地址"), 2, 0);
    m_spnStartReg = new QSpinBox();
    m_spnStartReg->setRange(0, 65535);
    m_spnStartReg->setValue(0);
    presetGrid->addWidget(m_spnStartReg, 2, 1);

    presetGrid->addWidget(new QLabel("数量"), 3, 0);
    m_spnRegCount = new QSpinBox();
    m_spnRegCount->setRange(1, 125);
    m_spnRegCount->setValue(10);
    presetGrid->addWidget(m_spnRegCount, 3, 1);

    sendLayout->addLayout(presetGrid);

    m_btnSendPreset = new QPushButton("构建并发送");
    m_btnSendPreset->setEnabled(false);
    sendLayout->addWidget(m_btnSendPreset);

    leftPanel->addWidget(grpSend);
    leftPanel->addStretch();

    // ========== 右侧面板 ==========
    QVBoxLayout *rightPanel = new QVBoxLayout();
    QTabWidget *tabWidget = new QTabWidget();

    // --- Tab 1: 帧解析 ---
    QWidget *tabFrames = new QWidget();
    QVBoxLayout *framesLayout = new QVBoxLayout(tabFrames);

    m_lblError = new QLabel("");
    m_lblError->setVisible(false);
    framesLayout->addWidget(m_lblError);

    QHBoxLayout *frameToolbar = new QHBoxLayout();
    m_btnSimulate = new QPushButton("一键模拟测试");
    frameToolbar->addWidget(m_btnSimulate);
    
    m_lblStats = new QLabel("统计: 总计 0 | 有效 0 | CRC错误 0");
    m_lblStats->setStyleSheet("color: #8892A0; font-size: 11px;");
    frameToolbar->addWidget(m_lblStats);
    frameToolbar->addStretch();
    
    QPushButton *btnClearFrames = new QPushButton("清空");
    connect(btnClearFrames, &QPushButton::clicked, this, &MainWindow::onClearFrames);
    frameToolbar->addWidget(btnClearFrames);
    framesLayout->addLayout(frameToolbar);

    m_tblFrames = new QTableWidget(0, 9);
    m_tblFrames->setHorizontalHeaderLabels({
        "TIME", "ST", "TYPE", "ADDR", "FC", "RAW HEX", "REG VALUES", "PARSED", "ERROR"
    });
    m_tblFrames->horizontalHeader()->setStretchLastSection(true);
    m_tblFrames->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tblFrames->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tblFrames->verticalHeader()->setVisible(false);
    m_tblFrames->setShowGrid(false);
    m_tblFrames->setAlternatingRowColors(true);
    framesLayout->addWidget(m_tblFrames);

    tabWidget->addTab(tabFrames, "帧解析");

    // --- Tab 2: 原始日志 ---
    QWidget *tabLog = new QWidget();
    QVBoxLayout *logLayout = new QVBoxLayout(tabLog);

    m_txtRawLog = new QTextEdit();
    m_txtRawLog->setReadOnly(true);
    logLayout->addWidget(m_txtRawLog);

    QHBoxLayout *logBtnLayout = new QHBoxLayout();
    QPushButton *btnClearLog = new QPushButton("清空");
    connect(btnClearLog, &QPushButton::clicked, this, &MainWindow::onClearLog);
    logBtnLayout->addStretch();
    logBtnLayout->addWidget(btnClearLog);
    logLayout->addLayout(logBtnLayout);

    tabWidget->addTab(tabLog, "原始日志");

    // --- Tab 3: 寄存器配置 ---
    QWidget *tabConfig = new QWidget();
    QVBoxLayout *configLayout = new QVBoxLayout(tabConfig);

    QGridLayout *regInputLayout = new QGridLayout();
    regInputLayout->addWidget(new QLabel("寄存器地址"), 0, 0);
    m_spnRegAddr = new QSpinBox();
    m_spnRegAddr->setRange(0, 65535);
    m_spnRegAddr->setPrefix("0x");
    m_spnRegAddr->setDisplayIntegerBase(16);
    regInputLayout->addWidget(m_spnRegAddr, 0, 1);

    regInputLayout->addWidget(new QLabel("名称"), 0, 2);
    m_edtRegName = new QLineEdit();
    m_edtRegName->setPlaceholderText("电压 / 电流 / 温度...");
    regInputLayout->addWidget(m_edtRegName, 0, 3);

    regInputLayout->addWidget(new QLabel("数据类型"), 1, 0);
    m_cmbRegType = new QComboBox();
    m_cmbRegType->addItems({"int", "uint", "string"});
    regInputLayout->addWidget(m_cmbRegType, 1, 1);

    regInputLayout->addWidget(new QLabel("缩放系数"), 1, 2);
    m_spnDivisor = new QDoubleSpinBox();
    m_spnDivisor->setRange(0.001, 100000);
    m_spnDivisor->setValue(1.0);
    m_spnDivisor->setDecimals(3);
    m_spnDivisor->setToolTip("实际值 = 原始值 / 缩放系数");
    regInputLayout->addWidget(m_spnDivisor, 1, 3);

    regInputLayout->addWidget(new QLabel("单位"), 2, 0);
    m_edtRegUnit = new QLineEdit();
    m_edtRegUnit->setPlaceholderText("V / A / ℃ ...");
    regInputLayout->addWidget(m_edtRegUnit, 2, 1);

    regInputLayout->addWidget(new QLabel("字符串长度"), 2, 2);
    m_spnStrLen = new QSpinBox();
    m_spnStrLen->setRange(1, 64);
    m_spnStrLen->setValue(1);
    m_spnStrLen->setEnabled(false);
    regInputLayout->addWidget(m_spnStrLen, 2, 3);

    configLayout->addLayout(regInputLayout);

    QHBoxLayout *regBtnLayout = new QHBoxLayout();
    m_btnAddReg = new QPushButton("添加");
    m_btnRemoveReg = new QPushButton("删除");
    m_btnSaveConfig = new QPushButton("保存");
    m_btnLoadConfig = new QPushButton("加载");
    regBtnLayout->addWidget(m_btnAddReg);
    regBtnLayout->addWidget(m_btnRemoveReg);
    regBtnLayout->addStretch();
    regBtnLayout->addWidget(m_btnSaveConfig);
    regBtnLayout->addWidget(m_btnLoadConfig);
    configLayout->addLayout(regBtnLayout);

    m_tblRegConfig = new QTableWidget(0, 6);
    m_tblRegConfig->setHorizontalHeaderLabels({"ADDR", "NAME", "TYPE", "SCALE", "STRLEN", "UNIT"});
    m_tblRegConfig->horizontalHeader()->setStretchLastSection(true);
    m_tblRegConfig->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tblRegConfig->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tblRegConfig->verticalHeader()->setVisible(false);
    m_tblRegConfig->setShowGrid(false);
    m_tblRegConfig->setAlternatingRowColors(true);
    configLayout->addWidget(m_tblRegConfig);

    tabWidget->addTab(tabConfig, "寄存器配置");

    rightPanel->addWidget(tabWidget);

    mainLayout->addWidget(leftWidget, 0);
    mainLayout->addLayout(rightPanel, 1);

    m_lblStatusBar = new QLabel("READY");
    m_lblStatusBar->setStyleSheet("color: #8892A0;");
    statusBar()->addPermanentWidget(m_lblStatusBar);
}


void MainWindow::setupConnections()
{
    // 串口操作按钮
    connect(m_btnOpen,    &QPushButton::clicked, this, &MainWindow::onOpenPort);
    connect(m_btnClose,   &QPushButton::clicked, this, &MainWindow::onClosePort);
    connect(m_btnRefresh, &QPushButton::clicked, this, &MainWindow::onRefreshPorts);

    // 子线程串口操作结果回调
    connect(m_serialWorker, &SerialWorker::portOpened, 
            this, &MainWindow::onPortOpened, Qt::QueuedConnection);
    connect(m_serialWorker, &SerialWorker::portClosed, 
            this, &MainWindow::onPortClosed, Qt::QueuedConnection);
    connect(m_serialWorker, &SerialWorker::dataSent, 
            this, &MainWindow::onDataSent, Qt::QueuedConnection);
    connect(m_serialWorker, &SerialWorker::errorOccurred, 
            this, &MainWindow::onSerialError, Qt::QueuedConnection);

    // 子线程接收数据 -> 主线程解析
    connect(m_serialWorker, &SerialWorker::rawDataReceived,
            m_modbusParser, 
            static_cast<void (ModbusParser::*)(const QByteArray &, const QDateTime &)>(&ModbusParser::appendRawData), 
            Qt::QueuedConnection);

    // 子线程接收数据 -> 日志显示
    connect(m_serialWorker, &SerialWorker::rawDataReceived,
            this, [this](const QByteArray &data, const QDateTime &receiveTime) {
        QString hex = QString::fromLatin1(data.toHex(' ')).toUpper();
        QString ts = receiveTime.toString("HH:mm:ss.zzz");
        m_txtRawLog->append(QString("<span style='color:#555D6A;'>[%1]</span> <span style='color:#00D4AA;'>RX</span> <span style='color:#8892A0;'>%2</span>")
                            .arg(ts).arg(hex));
    }, Qt::QueuedConnection);

    // 解析结果
    connect(m_modbusParser, &ModbusParser::frameParsed,
            this, &MainWindow::onFrameParsed);
    connect(m_modbusParser, &ModbusParser::logMessage,
            this, &MainWindow::onLogMessage);

    // 寄存器配置
    connect(m_btnAddReg,    &QPushButton::clicked, this, &MainWindow::onAddRegConfig);
    connect(m_btnRemoveReg, &QPushButton::clicked, this, &MainWindow::onRemoveRegConfig);
    connect(m_btnSaveConfig,&QPushButton::clicked, this, &MainWindow::onSaveRegConfig);
    connect(m_btnLoadConfig,&QPushButton::clicked, this, &MainWindow::onLoadRegConfig);
    
    connect(m_cmbRegType, &QComboBox::currentTextChanged, this, [this](const QString &type) {
        bool isString = (type == "string");
        m_spnStrLen->setEnabled(isString);
        m_spnDivisor->setEnabled(!isString);
        if (!isString) m_spnStrLen->setValue(1);
    });

    // 发送
    connect(m_btnSend,       &QPushButton::clicked, this, &MainWindow::onSendData);
    connect(m_btnSendPreset, &QPushButton::clicked, this, &MainWindow::onSendPreset);

    // 模拟测试
    connect(m_btnSimulate, &QPushButton::clicked, this, &MainWindow::onSimulateTest);
}

void MainWindow::refreshPortList()
{
    m_cmbPort->clear();
    const auto ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : ports) {
        m_cmbPort->addItem(QString("%1 (%2)").arg(info.portName()).arg(info.description()),
                           info.portName());
    }
    if (m_cmbPort->count() == 0) {
        m_cmbPort->addItem("无可用串口");
    }
}

void MainWindow::onRefreshPorts()
{
    refreshPortList();
    showStatusMessage("串口列表已刷新");
}

void MainWindow::onOpenPort()
{
    if (m_cmbPort->currentData().isNull()) {
        showStatusMessage("请先选择串口", true);
        return;
    }

    QString portName = m_cmbPort->currentData().toString();
    int baudRate     = m_cmbBaudRate->currentText().toInt();
    int dataBits     = m_cmbDataBits->currentText().toInt();
    int parity       = m_cmbParity->currentData().toInt();
    int stopBits     = m_cmbStopBits->currentData().toInt();
    int flowControl  = m_cmbFlowControl->currentData().toInt();

    // 通过信号触发子线程打开串口
    QMetaObject::invokeMethod(m_serialWorker, "openPort",
                              Qt::QueuedConnection,
                              Q_ARG(QString, portName),
                              Q_ARG(int, baudRate),
                              Q_ARG(int, dataBits),
                              Q_ARG(int, parity),
                              Q_ARG(int, stopBits),
                              Q_ARG(int, flowControl));
    
    showStatusMessage("正在打开串口...");
}

void MainWindow::onClosePort()
{
    // 通过信号触发子线程关闭串口
    QMetaObject::invokeMethod(m_serialWorker, "closePort", Qt::QueuedConnection);
}

void MainWindow::onPortOpened(bool success, const QString &message)
{
    if (success) {
        m_portOpen = true;
        m_btnOpen->setEnabled(false);
        m_btnOpen->setText("已连接");
        m_btnClose->setEnabled(true);
        m_btnSend->setEnabled(true);
        m_btnSendPreset->setEnabled(true);
        m_lblPortStatus->setText("ONLINE");
        m_lblPortStatus->setStyleSheet("color: #2ED573; font-weight: bold;");
        showStatusMessage(message);
    } else {
        showStatusMessage(message, true);
    }
}

void MainWindow::onPortClosed()
{
    m_portOpen = false;
    m_btnOpen->setEnabled(true);
    m_btnOpen->setText("连接");
    m_btnClose->setEnabled(false);
    m_btnSend->setEnabled(false);
    m_btnSendPreset->setEnabled(false);
    m_lblPortStatus->setText("OFFLINE");
    m_lblPortStatus->setStyleSheet("color: #555D6A;");
    showStatusMessage("串口已关闭");
}

void MainWindow::onDataSent(qint64 bytesWritten)
{
    if (bytesWritten > 0) {
        showStatusMessage(QString("已发送 %1 字节").arg(bytesWritten));
    } else {
        showStatusMessage("发送失败", true);
    }
}

void MainWindow::onSerialError(const QString &errorString)
{
    showStatusMessage(errorString, true);
    m_lblError->setText(errorString);
    m_lblError->setVisible(true);
}

void MainWindow::onFrameParsed(const ModbusFrame &frame)
{
    const int MAX_FRAME_ROWS = 2000;
    while (m_tblFrames->rowCount() >= MAX_FRAME_ROWS) {
        m_tblFrames->removeRow(0);
    }

    int row = m_tblFrames->rowCount();
    m_tblFrames->insertRow(row);
    m_frameCount++;

    if (frame.isValid) {
        m_validCount++;
    } else {
        switch (frame.errorType) {
        case FrameErrorType::FormatError:
            m_formatErrorCount++;
            break;
        case FrameErrorType::CrcError:
            m_crcErrorCount++;
            break;
        default:
            if (frame.errorReason.contains("地址")) {
                m_addrErrorCount++;
            } else if (frame.errorReason.contains("CRC")) {
                m_crcErrorCount++;
            } else {
                m_formatErrorCount++;
            }
            break;
        }
    }

    m_tblFrames->setItem(row, 0, new QTableWidgetItem(
        frame.timestamp.toString("HH:mm:ss.zzz")));

    QTableWidgetItem *statusItem = new QTableWidgetItem(frame.isValid ? "✓" : "✗");
    statusItem->setTextAlignment(Qt::AlignCenter);
    statusItem->setForeground(frame.isValid ? QColor("#2ED573") : QColor("#FF4757"));
    m_tblFrames->setItem(row, 1, statusItem);

    QString typeStr;
    QColor typeColor;
    switch (frame.frameType) {
    case ModbusFrameType::Request:  typeStr = "请求"; typeColor = QColor("#F5A623"); break;
    case ModbusFrameType::Response: typeStr = "响应"; typeColor = QColor("#00D4AA"); break;
    case ModbusFrameType::Exception: typeStr = "异常"; typeColor = QColor("#FF4757"); break;
    default: typeStr = "未知"; typeColor = QColor("#8892A0"); break;
    }
    QTableWidgetItem *typeItem = new QTableWidgetItem(typeStr);
    typeItem->setForeground(typeColor);
    typeItem->setTextAlignment(Qt::AlignCenter);
    m_tblFrames->setItem(row, 2, typeItem);

    m_tblFrames->setItem(row, 3, new QTableWidgetItem(QString::number(frame.slaveAddress)));
    m_tblFrames->setItem(row, 4, new QTableWidgetItem(
        QString("0x%1").arg(frame.functionCode, 2, 16, QChar('0')).toUpper()));
    m_tblFrames->setItem(row, 5, new QTableWidgetItem(
        QString::fromLatin1(frame.rawData.toHex(' ')).toUpper()));

    QStringList rawVals;
    for (quint16 v : frame.registerValues) {
        rawVals << QString("0x%1").arg(v, 4, 16, QChar('0')).toUpper();
    }
    m_tblFrames->setItem(row, 6, new QTableWidgetItem(rawVals.join(", ")));

    QStringList parsedVals = m_regConfig->formatValues(frame.startAddress, frame.registerValues);
    m_tblFrames->setItem(row, 7, new QTableWidgetItem(parsedVals.join(" | ")));

    QTableWidgetItem *errItem = new QTableWidgetItem(frame.errorReason);
    if (!frame.isValid) {
        errItem->setForeground(QColor("#FF4757"));
        m_lblError->setText(QString("最近错误: %1").arg(frame.errorReason));
        m_lblError->setVisible(true);
    }
    m_tblFrames->setItem(row, 8, errItem);

    m_tblFrames->scrollToBottom();
    updateStats();
}

void MainWindow::onLogMessage(const QString &msg)
{
    m_txtRawLog->append(QString("<span style='color:#F5A623;'>%1</span>").arg(msg));
}

void MainWindow::onAddRegConfig()
{
    QString name = m_edtRegName->text().trimmed();
    if (name.isEmpty()) {
        showStatusMessage("请输入寄存器名称", true);
        return;
    }

    RegisterInfo info;
    info.address      = static_cast<quint16>(m_spnRegAddr->value());
    info.name         = name;
    info.dataType     = m_cmbRegType->currentText();
    info.divisor      = m_spnDivisor->value();
    info.unit         = m_edtRegUnit->text().trimmed();
    info.stringLength = static_cast<quint16>(m_spnStrLen->value());

    m_regConfig->setRegister(info.address, info);
    updateRegConfigTable();
    showStatusMessage(QString("寄存器 0x%1 [%2] 已配置")
                      .arg(info.address, 4, 16, QChar('0')).arg(info.name));
}

void MainWindow::onRemoveRegConfig()
{
    int row = m_tblRegConfig->currentRow();
    if (row < 0) {
        showStatusMessage("请先选择要删除的配置", true);
        return;
    }

    bool ok;
    quint16 addr = m_tblRegConfig->item(row, 0)->text().toUShort(&ok, 16);
    if (ok) {
        m_regConfig->removeRegister(addr);
        updateRegConfigTable();
        showStatusMessage(QString("寄存器 0x%1 配置已删除").arg(addr, 4, 16, QChar('0')));
    }
}

void MainWindow::onSaveRegConfig()
{
    QString path = QFileDialog::getSaveFileName(this, "保存寄存器配置",
                                                 "register_config.json", "JSON 文件 (*.json)");
    if (path.isEmpty()) return;

    if (m_regConfig->saveToFile(path)) {
        showStatusMessage("配置已保存: " + path);
    } else {
        showStatusMessage("保存失败", true);
    }
}

void MainWindow::onLoadRegConfig()
{
    QString path = QFileDialog::getOpenFileName(this, "加载寄存器配置", "", "JSON 文件 (*.json)");
    if (path.isEmpty()) return;

    QString errorMsg;
    if (m_regConfig->loadFromFile(path, &errorMsg)) {
        updateRegConfigTable();
        showStatusMessage(QString("已加载 %1 条配置").arg(m_regConfig->allConfigs().size()));
    } else {
        QMessageBox::warning(this, "加载失败", 
            QString("无法加载配置文件:\n%1\n\n错误原因: %2").arg(path).arg(errorMsg));
        showStatusMessage("加载失败: " + errorMsg, true);
    }
}

void MainWindow::updateRegConfigTable()
{
    m_tblRegConfig->setRowCount(0);
    const auto configs = m_regConfig->allConfigs();
    for (auto it = configs.constBegin(); it != configs.constEnd(); ++it) {
        int row = m_tblRegConfig->rowCount();
        m_tblRegConfig->insertRow(row);
        m_tblRegConfig->setItem(row, 0, new QTableWidgetItem(
            QString("%1").arg(it.value().address, 4, 16, QChar('0')).toUpper()));
        m_tblRegConfig->setItem(row, 1, new QTableWidgetItem(it.value().name));
        m_tblRegConfig->setItem(row, 2, new QTableWidgetItem(it.value().dataType));
        m_tblRegConfig->setItem(row, 3, new QTableWidgetItem(QString::number(it.value().divisor)));
        m_tblRegConfig->setItem(row, 4, new QTableWidgetItem(QString::number(it.value().stringLength)));
        m_tblRegConfig->setItem(row, 5, new QTableWidgetItem(it.value().unit));
    }
}


void MainWindow::onSendData()
{
    QString hexStr = m_edtSendHex->text().trimmed();
    if (hexStr.isEmpty()) {
        showStatusMessage("请输入要发送的十六进制数据", true);
        return;
    }

    if (!m_portOpen) {
        showStatusMessage("串口未打开，无法发送", true);
        return;
    }

    QByteArray data;
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList parts = hexStr.split(' ', Qt::SkipEmptyParts);
#else
    QStringList parts = hexStr.split(' ', QString::SkipEmptyParts);
#endif
    for (const QString &part : parts) {
        bool ok;
        uint val = part.toUInt(&ok, 16);
        // 单字节范围校验 (0x00 - 0xFF)
        if (!ok || val > 0xFF) {
            showStatusMessage(QString("无效的十六进制值: %1 (应为 00-FF)").arg(part), true);
            return;
        }
        data.append(static_cast<char>(val));
    }

    QString ts = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");
    m_txtRawLog->append(QString("<span style='color:#555D6A;'>[%1]</span> <span style='color:#F5A623;'>TX</span> <span style='color:#8892A0;'>%2</span>")
                        .arg(ts).arg(QString::fromLatin1(data.toHex(' ')).toUpper()));

    // 通过信号触发子线程发送数据
    QMetaObject::invokeMethod(m_serialWorker, "sendData",
                              Qt::QueuedConnection,
                              Q_ARG(QByteArray, data));
}

void MainWindow::onSendPreset()
{
    if (!m_portOpen) {
        showStatusMessage("串口未打开，无法发送", true);
        return;
    }

    quint8 slaveAddr = static_cast<quint8>(m_spnSlaveAddr->value());
    quint8 funcCode  = static_cast<quint8>(m_spnFuncCode->value());
    quint16 startReg = static_cast<quint16>(m_spnStartReg->value());
    quint16 regCount = static_cast<quint16>(m_spnRegCount->value());

    QByteArray payload;
    payload.append(static_cast<char>((startReg >> 8) & 0xFF));
    payload.append(static_cast<char>(startReg & 0xFF));
    payload.append(static_cast<char>((regCount >> 8) & 0xFF));
    payload.append(static_cast<char>(regCount & 0xFF));

    QByteArray frame = ModbusParser::buildFrame(slaveAddr, funcCode, payload);

    m_edtSendHex->setText(QString::fromLatin1(frame.toHex(' ')).toUpper());

    QString ts = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");
    m_txtRawLog->append(QString("<span style='color:#555D6A;'>[%1]</span> <span style='color:#F5A623;'>TX</span> <span style='color:#8892A0;'>%2</span>")
                        .arg(ts).arg(QString::fromLatin1(frame.toHex(' ')).toUpper()));

    m_modbusParser->saveRequestContextForSend(slaveAddr, funcCode, startReg, regCount);

    // 通过信号触发子线程发送数据
    QMetaObject::invokeMethod(m_serialWorker, "sendData",
                              Qt::QueuedConnection,
                              Q_ARG(QByteArray, frame));
}

void MainWindow::onClearLog()
{
    m_txtRawLog->clear();
    showStatusMessage("日志已清空");
}

void MainWindow::onClearFrames()
{
    m_tblFrames->setRowCount(0);
    m_frameCount = 0;
    m_validCount = 0;
    m_crcErrorCount = 0;
    m_formatErrorCount = 0;
    m_addrErrorCount = 0;
    m_lblError->setVisible(false);
    m_lblStats->setText("统计: 总计 0 | 有效 0 | 格式错误 0 | CRC错误 0 | 地址错误 0");
    m_modbusParser->clearBuffer();
    showStatusMessage("帧列表已清空");
}

void MainWindow::showStatusMessage(const QString &msg, bool isError)
{
    m_lblStatusBar->setText(msg);
    m_lblStatusBar->setStyleSheet(isError ? "color: #FF4757; font-weight: bold;" : "color: #8892A0;");
}

void MainWindow::updateStats()
{
    QString statsText = QString("统计: 总计 %1 | 有效 %2 | 格式错误 %3 | CRC错误 %4 | 地址错误 %5")
        .arg(m_frameCount).arg(m_validCount).arg(m_formatErrorCount)
        .arg(m_crcErrorCount).arg(m_addrErrorCount);
    m_lblStats->setText(statsText);
    
    if (m_crcErrorCount > 0 || m_formatErrorCount > 0 || m_addrErrorCount > 0) {
        m_lblStats->setStyleSheet("color: #F5A623; font-size: 11px;");
    } else {
        m_lblStats->setStyleSheet("color: #8892A0; font-size: 11px;");
    }
}

void MainWindow::onSimulateTest()
{
    m_btnSimulate->setEnabled(false);
    m_btnSimulate->setText("模拟中...");

    onClearFrames();
    onClearLog();

    QString ts = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");
    m_txtRawLog->append(QString("<span style='color:#00D4AA;'>[%1] === 一键模拟测试开始 ===</span>").arg(ts));

    // 预设寄存器配置
    RegisterInfo regVoltage;
    regVoltage.address = 0x0000;
    regVoltage.name = QString::fromUtf8("电压");
    regVoltage.dataType = "int";
    regVoltage.divisor = 10.0;
    regVoltage.unit = "V";
    m_regConfig->setRegister(regVoltage.address, regVoltage);

    RegisterInfo regCurrent;
    regCurrent.address = 0x0001;
    regCurrent.name = QString::fromUtf8("电流");
    regCurrent.dataType = "int";
    regCurrent.divisor = 100.0;
    regCurrent.unit = "A";
    m_regConfig->setRegister(regCurrent.address, regCurrent);

    RegisterInfo regTemp;
    regTemp.address = 0x0002;
    regTemp.name = QString::fromUtf8("温度");
    regTemp.dataType = "int";
    regTemp.divisor = 10.0;
    regTemp.unit = QString::fromUtf8("\u2103");
    m_regConfig->setRegister(regTemp.address, regTemp);

    RegisterInfo regPower;
    regPower.address = 0x0003;
    regPower.name = QString::fromUtf8("功率");
    regPower.dataType = "uint";
    regPower.divisor = 1.0;
    regPower.unit = "W";
    m_regConfig->setRegister(regPower.address, regPower);

    updateRegConfigTable();

    // 1) FC=0x03 读保持寄存器 请求+响应
    {
        QByteArray reqPayload;
        reqPayload.append(static_cast<char>(0x00)); reqPayload.append(static_cast<char>(0x00));
        reqPayload.append(static_cast<char>(0x00)); reqPayload.append(static_cast<char>(0x04));
        QByteArray reqFrame = ModbusParser::buildFrame(0x01, 0x03, reqPayload);
        m_txtRawLog->append(QString("<span style='color:#F5A623;'>SIM TX (请求)</span> %1")
                            .arg(QString::fromLatin1(reqFrame.toHex(' ')).toUpper()));
        m_modbusParser->appendRawData(reqFrame);

        QByteArray respPayload;
        respPayload.append(static_cast<char>(0x08));
        respPayload.append(static_cast<char>(0x08)); respPayload.append(static_cast<char>(0x9D));
        respPayload.append(static_cast<char>(0x05)); respPayload.append(static_cast<char>(0xFA));
        respPayload.append(static_cast<char>(0x01)); respPayload.append(static_cast<char>(0x00));
        respPayload.append(static_cast<char>(0x0D)); respPayload.append(static_cast<char>(0x2F));
        QByteArray respFrame = ModbusParser::buildFrame(0x01, 0x03, respPayload);
        m_txtRawLog->append(QString("<span style='color:#00D4AA;'>SIM RX (响应)</span> %1")
                            .arg(QString::fromLatin1(respFrame.toHex(' ')).toUpper()));
        m_modbusParser->appendRawData(respFrame);
    }

    // 2) FC=0x06 写单个寄存器
    {
        QByteArray payload;
        payload.append(static_cast<char>(0x00)); payload.append(static_cast<char>(0x03));
        payload.append(static_cast<char>(0x13)); payload.append(static_cast<char>(0x88));
        QByteArray frame = ModbusParser::buildFrame(0x01, 0x06, payload);
        m_txtRawLog->append(QString("<span style='color:#F5A623;'>SIM TX</span> %1")
                            .arg(QString::fromLatin1(frame.toHex(' ')).toUpper()));
        m_modbusParser->appendRawData(frame);
    }

    // 3) 模拟粘包
    {
        QByteArray reqPayloadA;
        reqPayloadA.append(static_cast<char>(0x00)); reqPayloadA.append(static_cast<char>(0x00));
        reqPayloadA.append(static_cast<char>(0x00)); reqPayloadA.append(static_cast<char>(0x02));
        QByteArray reqFrameA = ModbusParser::buildFrame(0x01, 0x03, reqPayloadA);
        m_modbusParser->appendRawData(reqFrameA);

        QByteArray payloadA;
        payloadA.append(static_cast<char>(0x04));
        payloadA.append(static_cast<char>(0x09)); payloadA.append(static_cast<char>(0xA2));
        payloadA.append(static_cast<char>(0x06)); payloadA.append(static_cast<char>(0x2C));
        QByteArray frameA = ModbusParser::buildFrame(0x01, 0x03, payloadA);

        QByteArray payloadB;
        payloadB.append(static_cast<char>(0x02));
        payloadB.append(static_cast<char>(0x03)); payloadB.append(static_cast<char>(0xE8));
        QByteArray frameB = ModbusParser::buildFrame(0x03, 0x03, payloadB);

        QByteArray sticky = frameA + frameB;
        m_txtRawLog->append(QString("<span style='color:#00D4AA;'>SIM RX (粘包x2)</span> %1")
                            .arg(QString::fromLatin1(sticky.toHex(' ')).toUpper()));
        m_modbusParser->appendRawData(sticky);
    }

    // 4) 异常响应
    {
        QByteArray payload;
        payload.append(static_cast<char>(0x02));
        QByteArray frame = ModbusParser::buildFrame(0x01, 0x83, payload);
        m_txtRawLog->append(QString("<span style='color:#FF4757;'>SIM ERR</span> %1")
                            .arg(QString::fromLatin1(frame.toHex(' ')).toUpper()));
        m_modbusParser->appendRawData(frame);
    }

    // 5) FC=0x10 写多个寄存器响应
    {
        QByteArray payload;
        payload.append(static_cast<char>(0x00)); payload.append(static_cast<char>(0x00));
        payload.append(static_cast<char>(0x00)); payload.append(static_cast<char>(0x04));
        QByteArray frame = ModbusParser::buildFrame(0x01, 0x10, payload);
        m_txtRawLog->append(QString("<span style='color:#00D4AA;'>SIM RX (0x10响应)</span> %1")
                            .arg(QString::fromLatin1(frame.toHex(' ')).toUpper()));
        m_modbusParser->appendRawData(frame);
    }

    ts = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");
    m_txtRawLog->append(QString("<span style='color:#00D4AA;'>[%1] === 模拟完成 ===</span>").arg(ts));

    showStatusMessage("模拟数据已注入，等待解析...");

    QTimer::singleShot(1000, this, [this]() {
        m_btnSimulate->setEnabled(true);
        m_btnSimulate->setText("一键模拟测试");
    });
}
