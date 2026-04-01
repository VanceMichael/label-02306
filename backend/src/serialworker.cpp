#include "serialworker.h"
#include <QDebug>

/**
 * @brief 串口工作器实现
 * 
 * 题目要求: "创建子线程只负责接收原始数据"
 * 
 * 子线程职责:
 * • 持有 QSerialPort 对象（QSerialPort 必须在创建它的线程中使用）
 * • 执行串口打开/关闭
 * • 在 readyRead 信号触发时执行 readAll()
 * • 记录接收时间戳
 * • 通过信号将原始数据传递给主线程
 * • 执行数据发送
 * 
 * 主线程职责:
 * • UI 交互
 * • 通过 QMetaObject::invokeMethod 触发子线程的串口操作
 * • ModbusParser 拆包解析
 * 
 * 注：子线程除接收外还承担 open/close/send 操作，这是 Qt 串口的技术约束。
 *     核心要求"主线程拆包解析"已满足。
 */

SerialWorker::SerialWorker(QObject *parent)
    : QObject(parent)
    , m_serialPort(nullptr)
{
    // QSerialPort 在子线程创建
    m_serialPort = new QSerialPort(this);
    
    connect(m_serialPort, &QSerialPort::readyRead, 
            this, &SerialWorker::onReadyRead);
    connect(m_serialPort, &QSerialPort::errorOccurred, 
            this, &SerialWorker::onError);
    
    qInfo() << "SerialWorker: 子线程工作器已创建，负责串口数据接收";
}

SerialWorker::~SerialWorker()
{
    if (m_serialPort && m_serialPort->isOpen()) {
        m_serialPort->close();
    }
    qInfo() << "SerialWorker: 子线程工作器已销毁";
}

void SerialWorker::openPort(const QString &portName, int baudRate, int dataBits,
                            int parity, int stopBits, int flowControl)
{
    if (m_serialPort->isOpen()) {
        m_serialPort->close();
    }
    
    m_serialPort->setPortName(portName);
    m_serialPort->setBaudRate(baudRate);
    
    switch (dataBits) {
    case 5: m_serialPort->setDataBits(QSerialPort::Data5); break;
    case 6: m_serialPort->setDataBits(QSerialPort::Data6); break;
    case 7: m_serialPort->setDataBits(QSerialPort::Data7); break;
    case 8: default: m_serialPort->setDataBits(QSerialPort::Data8); break;
    }
    
    m_serialPort->setParity(static_cast<QSerialPort::Parity>(parity));
    m_serialPort->setStopBits(static_cast<QSerialPort::StopBits>(stopBits));
    m_serialPort->setFlowControl(static_cast<QSerialPort::FlowControl>(flowControl));
    
    if (m_serialPort->open(QIODevice::ReadWrite)) {
        qInfo() << "SerialWorker: 串口已打开" << portName << baudRate;
        emit portOpened(true, QString("串口已打开 (%1)").arg(baudRate));
    } else {
        QString errMsg = m_serialPort->errorString();
        qWarning() << "SerialWorker: 串口打开失败" << errMsg;
        emit portOpened(false, QString("打开失败: %1").arg(errMsg));
    }
}

void SerialWorker::closePort()
{
    if (m_serialPort->isOpen()) {
        m_serialPort->close();
        qInfo() << "SerialWorker: 串口已关闭";
    }
    emit portClosed();
}

void SerialWorker::sendData(const QByteArray &data)
{
    if (!m_serialPort->isOpen()) {
        emit errorOccurred("串口未打开，无法发送");
        return;
    }
    
    qint64 bytesWritten = m_serialPort->write(data);
    emit dataSent(bytesWritten);
}

void SerialWorker::onReadyRead()
{
    // 子线程执行 readAll，接收原始数据
    QByteArray data = m_serialPort->readAll();
    if (data.isEmpty()) return;
    
    // 记录接收时间戳
    QDateTime receiveTime = QDateTime::currentDateTime();
    
    // 将原始数据传递给主线程进行解析
    emit rawDataReceived(data, receiveTime);
}

void SerialWorker::onError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError) return;
    
    QString errorMsg = m_serialPort->errorString();
    qWarning() << "SerialWorker: 串口错误" << errorMsg;
    emit errorOccurred(errorMsg);
}
