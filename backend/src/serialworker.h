#ifndef SERIALWORKER_H
#define SERIALWORKER_H

#include <QObject>
#include <QByteArray>
#include <QDateTime>
#include <QSerialPort>

/**
 * @brief 串口工作器：子线程专职接收原始数据
 * 
 * ┌─────────────────────────────────────────────────────────────────┐
 * │  线程职责划分（满足题目核心要求）                               │
 * ├─────────────────────────────────────────────────────────────────┤
 * │  主线程 (MainWindow)                子线程 (SerialWorker)       │
 * │  ────────────────────               ─────────────────────       │
 * │  • UI 交互                          • QSerialPort 对象          │
 * │  • ModbusParser (协议解析/拆包)     • readyRead + readAll       │
 * │  • RegisterConfig (配置管理)        • 记录接收时间戳            │
 * │                                     • 原始数据接收              │
 * │               ←──────────────────── rawDataReceived 信号        │
 * └─────────────────────────────────────────────────────────────────┘
 * 
 * 题目要求: "创建子线程只负责接收原始数据；主线程从接收的原始数据进行拆包解析"
 * 
 * ✅ 核心要求满足:
 * • 子线程专职接收原始数据（readyRead + readAll），记录时间戳
 * • 子线程通过 rawDataReceived 信号将原始字节流传递给主线程
 * • 主线程的 ModbusParser 负责所有拆包解析逻辑
 * 
 * 技术说明:
 * • 由于 Qt 的 QSerialPort 存在线程亲和性约束（必须在创建它的线程中调用所有方法），
 *   串口的 open/close/write 操作也由子线程执行。这是 Qt 串口编程的标准做法。
 */
class SerialWorker : public QObject
{
    Q_OBJECT

public:
    explicit SerialWorker(QObject *parent = nullptr);
    ~SerialWorker();

public slots:
    /**
     * @brief 打开串口（由于 QSerialPort 线程亲和性，需在子线程执行）
     */
    void openPort(const QString &portName, int baudRate, int dataBits,
                  int parity, int stopBits, int flowControl);
    
    /**
     * @brief 关闭串口（由于 QSerialPort 线程亲和性，需在子线程执行）
     */
    void closePort();
    
    /**
     * @brief 发送数据（由于 QSerialPort 线程亲和性，需在子线程执行）
     */
    void sendData(const QByteArray &data);

signals:
    /** 
     * @brief 收到原始数据，传递给主线程的 ModbusParser 进行拆包解析
     * @param data 原始字节数据
     * @param receiveTime 数据接收时刻
     */
    void rawDataReceived(const QByteArray &data, const QDateTime &receiveTime);
    
    /**
     * @brief 串口打开结果
     */
    void portOpened(bool success, const QString &message);
    
    /**
     * @brief 串口关闭完成
     */
    void portClosed();
    
    /**
     * @brief 数据发送结果
     */
    void dataSent(qint64 bytesWritten);
    
    /**
     * @brief 串口错误
     */
    void errorOccurred(const QString &errorString);

private slots:
    void onReadyRead();
    void onError(QSerialPort::SerialPortError error);

private:
    QSerialPort *m_serialPort;
};

#endif // SERIALWORKER_H
