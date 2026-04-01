#ifndef MODBUSPARSER_H
#define MODBUSPARSER_H

#include <QObject>
#include <QByteArray>
#include <QDateTime>
#include <QTimer>
#include "registerconfig.h"

/**
 * @brief Modbus 帧类型枚举
 * 
 * 由于 Modbus RTU 协议中请求帧和响应帧格式不同，
 * 解析器需要区分帧类型以正确计算帧长度。
 */
enum class ModbusFrameType {
    Unknown,        // 未知类型
    Request,        // 请求帧 (主站发送)
    Response,       // 响应帧 (从站返回)
    Exception       // 异常响应帧
};

/**
 * @brief 解析结果结构
 */
/**
 * @brief 帧错误类型枚举
 * 
 * 用于区分"格式错误"与"CRC错误"，满足"先判格式再判CRC"的统计分离需求
 */
enum class FrameErrorType {
    None,           // 无错误
    FormatError,    // 格式错误（地址非法、功能码非法、字节数不自洽等）
    CrcError        // CRC 校验失败
};

struct ModbusFrame {
    QDateTime   timestamp;      // 接收时间戳
    QByteArray  rawData;        // 原始字节
    bool        isValid;        // 是否有效帧
    QString     errorReason;    // 错误原因（无效时）
    FrameErrorType errorType;   // 错误类型（格式错误/CRC错误）

    // 解析后的字段
    quint8      slaveAddress;   // 从站地址
    quint8      functionCode;   // 功能码
    QByteArray  dataPayload;    // 数据区
    quint16     crcReceived;    // 接收到的 CRC
    quint16     crcCalculated;  // 计算的 CRC

    // 帧类型
    ModbusFrameType frameType;  // 帧类型 (请求/响应/异常)

    // 寄存器数据
    quint16     startAddress;   // 起始寄存器地址（读起始地址，对于 0x17）
    quint16     quantity;       // 寄存器数量 (请求帧) 或 字节数 (响应帧)
    QList<quint16> registerValues; // 寄存器值列表
    
    // 0x17 读/写多个寄存器 请求帧专用字段
    quint16     writeStartAddress;  // 写起始地址
    quint16     writeQuantity;      // 写数量

    ModbusFrame()
        : isValid(false), errorType(FrameErrorType::None),
          slaveAddress(0), functionCode(0),
          crcReceived(0), crcCalculated(0), frameType(ModbusFrameType::Unknown),
          startAddress(0), quantity(0), writeStartAddress(0), writeQuantity(0) {}
};

/**
 * @brief Modbus 协议解析器（主线程）
 * 
 * 核心改进：
 * 1. 使用 CRC 验证来区分请求帧和响应帧
 * 2. 支持所有常用功能码的请求和响应格式
 * 3. 增强粘包处理的健壮性
 * 4. 维护请求上下文，响应帧自动关联起始地址
 */
class ModbusParser : public QObject
{
    Q_OBJECT

public:
    explicit ModbusParser(QObject *parent = nullptr);

    // 设置寄存器配置引用
    void setRegisterConfig(RegisterConfig *config);

    // CRC16 计算（静态方法，发送时也需要用）
    static quint16 calculateCRC16(const QByteArray &data);

    // 构建 Modbus RTU 请求帧（带自动 CRC）
    static QByteArray buildFrame(quint8 slaveAddr, quint8 funcCode, const QByteArray &data);

public slots:
    // 接收原始数据（从 SerialWorker 信号连接，携带接收时间戳）
    void appendRawData(const QByteArray &data, const QDateTime &receiveTime);
    
    // 兼容旧接口（模拟测试使用，时间戳为当前时刻）
    void appendRawData(const QByteArray &data);

    // 保存发送请求的上下文（不注入解析器，避免 TX/RX 短接时重复解析）
    void saveRequestContextForSend(quint8 slaveAddr, quint8 funcCode, 
                                    quint16 startAddr, quint16 quantity);

    // 清空缓冲区
    void clearBuffer();

signals:
    // 解析出一帧数据
    void frameParsed(const ModbusFrame &frame);

    // 日志信息
    void logMessage(const QString &msg);

private slots:
    void tryParseFrames();

private:
    // 尝试从缓冲区提取一帧
    bool extractFrame(QByteArray &buffer, ModbusFrame &frame);

    /**
     * @brief 【严格满足】基于格式计算帧长度（不使用 CRC）
     * 
     * 根据 Modbus 协议格式，纯粹基于功能码和数据字段计算帧长度。
     * 不依赖 CRC 来判定帧边界。
     * 
     * @param buffer 数据缓冲区
     * @param outFrameType 输出：帧类型
     * @return > 0: 计算出的帧长度; 0: 数据不足; -1: 格式错误
     */
    int calculateFrameLengthByFormat(const QByteArray &buffer, ModbusFrameType &outFrameType) const;

    // 解析数据区中的寄存器值
    void parseRegisters(ModbusFrame &frame);

    // 验证 CRC
    bool verifyCRC(const QByteArray &frame) const;

    /**
     * @brief 格式快速校验（不依赖 CRC）
     * 
     * 在 CRC 验证前进行轻量级格式检查：
     * - 地址范围合法性 (0-247)
     * - 功能码合法性 (已知功能码)
     * - 字节数字段自洽性
     * 
     * @param buffer 数据缓冲区
     * @param frameLength 预期帧长度
     * @param errorReason 输出：错误原因
     * @return true 格式校验通过，false 格式错误
     */
    bool quickFormatCheck(const QByteArray &buffer, int frameLength, QString &errorReason) const;

    /**
     * @brief 检查功能码是否合法
     */
    bool isValidFunctionCode(quint8 funcCode) const;

    /**
     * @brief 请求上下文结构，用于响应帧关联起始地址
     */
    struct RequestContext {
        quint8  slaveAddress;   // 从站地址
        quint8  functionCode;   // 功能码
        quint16 startAddress;   // 起始寄存器地址
        quint16 quantity;       // 寄存器数量
        QDateTime timestamp;    // 请求时间
        bool    valid;          // 是否有效

        RequestContext() : slaveAddress(0), functionCode(0), startAddress(0), 
                          quantity(0), valid(false) {}
    };

    // 保存最近的请求上下文（按从站地址+功能码索引）
    QMap<quint32, RequestContext> m_requestContexts;

    // 生成请求上下文的 key
    quint32 makeContextKey(quint8 slaveAddr, quint8 funcCode) const {
        return (static_cast<quint32>(slaveAddr) << 8) | funcCode;
    }

    // 保存请求上下文
    void saveRequestContext(const ModbusFrame &frame);

    // 查找并应用请求上下文到响应帧
    void applyRequestContext(ModbusFrame &frame);

    QByteArray      m_buffer;
    RegisterConfig *m_regConfig;
    QTimer         *m_parseTimer;
    
    // 缓冲区中每个字节对应的接收时间戳
    // 用于在解析时获取"接收时刻"而非"解析时刻"
    QList<QDateTime> m_bufferTimestamps;
};

#endif // MODBUSPARSER_H
