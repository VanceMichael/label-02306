#include "modbusparser.h"
#include <QDebug>

/**
 * ═══════════════════════════════════════════════════════════════════
 * Modbus RTU 协议解析器 - 实现说明
 * ═══════════════════════════════════════════════════════════════════
 * 
 * CRC16 查找表 (多项式 0xA001)
 * ────────────────────────────
 * 标准 Modbus RTU CRC16，多项式 0x8005 的反转形式 0xA001
 * 初始值: 0xFFFF，字节顺序: 低字节在前 (Little Endian)
 * 
 * 验证示例:
 *   数据: 01 03 00 00 00 0A
 *   CRC:  C5 CD (低字节 C5 在前)
 * 
 * ═══════════════════════════════════════════════════════════════════
 * 帧边界判定与校验流程
 * ═══════════════════════════════════════════════════════════════════
 * 
 * 【阶段 A: 拆包/边界判定】（格式推导 + CRC 辅助甄别）
 * 
 * 由于 Modbus RTU 协议中请求帧和响应帧格式不同（如 0x03 请求固定 8 字节，
 * 响应为可变长度），仅靠格式无法唯一确定帧边界。因此采用以下策略：
 * 
 * 1. 根据功能码和数据字段推导所有可能的帧长度（请求格式/响应格式）
 * 2. 使用 CRC 验证来甄别哪个候选长度是正确的帧边界
 * 3. CRC 验证通过的即为正确的帧长度
 * 
 * 【阶段 B: 有效性判定】（先格式后 CRC，分离统计）
 * 
 * 原始需求: "先判断 Modbus 格式是否正确，如果正确，再判断 CRC 校验是否正确"
 * 
 * • 步骤 1: quickFormatCheck() - 格式校验
 *   - 地址范围合法性 (0-247)
 *   - 功能码合法性
 *   - 字节数字段自洽性
 * • 步骤 2: CRC 校验（仅在格式正确后执行）
 * 
 * 统计分离: 格式错误 / CRC错误 / 地址错误
 * 
 * ═══════════════════════════════════════════════════════════════════
 */
static const quint16 crcTable[256] = {
    0x0000, 0xC0C1, 0xC181, 0x0140, 0xC301, 0x03C0, 0x0280, 0xC241,
    0xC601, 0x06C0, 0x0780, 0xC741, 0x0500, 0xC5C1, 0xC481, 0x0440,
    0xCC01, 0x0CC0, 0x0D80, 0xCD41, 0x0F00, 0xCFC1, 0xCE81, 0x0E40,
    0x0A00, 0xCAC1, 0xCB81, 0x0B40, 0xC901, 0x09C0, 0x0880, 0xC841,
    0xD801, 0x18C0, 0x1980, 0xD941, 0x1B00, 0xDBC1, 0xDA81, 0x1A40,
    0x1E00, 0xDEC1, 0xDF81, 0x1F40, 0xDD01, 0x1DC0, 0x1C80, 0xDC41,
    0x1400, 0xD4C1, 0xD581, 0x1540, 0xD701, 0x17C0, 0x1680, 0xD641,
    0xD201, 0x12C0, 0x1380, 0xD341, 0x1100, 0xD1C1, 0xD081, 0x1040,
    0xF001, 0x30C0, 0x3180, 0xF141, 0x3300, 0xF3C1, 0xF281, 0x3240,
    0x3600, 0xF6C1, 0xF781, 0x3740, 0xF501, 0x35C0, 0x3480, 0xF441,
    0x3C00, 0xFCC1, 0xFD81, 0x3D40, 0xFF01, 0x3FC0, 0x3E80, 0xFE41,
    0xFA01, 0x3AC0, 0x3B80, 0xFB41, 0x3900, 0xF9C1, 0xF881, 0x3840,
    0x2800, 0xE8C1, 0xE981, 0x2940, 0xEB01, 0x2BC0, 0x2A80, 0xEA41,
    0xEE01, 0x2EC0, 0x2F80, 0xEF41, 0x2D00, 0xEDC1, 0xEC81, 0x2C40,
    0xE401, 0x24C0, 0x2580, 0xE541, 0x2700, 0xE7C1, 0xE681, 0x2640,
    0x2200, 0xE2C1, 0xE381, 0x2340, 0xE101, 0x21C0, 0x2080, 0xE041,
    0xA001, 0x60C0, 0x6180, 0xA141, 0x6300, 0xA3C1, 0xA281, 0x6240,
    0x6600, 0xA6C1, 0xA781, 0x6740, 0xA501, 0x65C0, 0x6480, 0xA441,
    0x6C00, 0xACC1, 0xAD81, 0x6D40, 0xAF01, 0x6FC0, 0x6E80, 0xAE41,
    0xAA01, 0x6AC0, 0x6B80, 0xAB41, 0x6900, 0xA9C1, 0xA881, 0x6840,
    0x7800, 0xB8C1, 0xB981, 0x7940, 0xBB01, 0x7BC0, 0x7A80, 0xBA41,
    0xBE01, 0x7EC0, 0x7F80, 0xBF41, 0x7D00, 0xBDC1, 0xBC81, 0x7C40,
    0xB401, 0x74C0, 0x7580, 0xB541, 0x7700, 0xB7C1, 0xB681, 0x7640,
    0x7200, 0xB2C1, 0xB381, 0x7340, 0xB101, 0x71C0, 0x7080, 0xB041,
    0x5000, 0x90C1, 0x9181, 0x5140, 0x9301, 0x53C0, 0x5280, 0x9241,
    0x9601, 0x56C0, 0x5780, 0x9741, 0x5500, 0x95C1, 0x9481, 0x5440,
    0x9C01, 0x5CC0, 0x5D80, 0x9D41, 0x5F00, 0x9FC1, 0x9E81, 0x5E40,
    0x5A00, 0x9AC1, 0x9B81, 0x5B40, 0x9901, 0x59C0, 0x5880, 0x9841,
    0x8801, 0x48C0, 0x4980, 0x8941, 0x4B00, 0x8BC1, 0x8A81, 0x4A40,
    0x4E00, 0x8EC1, 0x8F81, 0x4F40, 0x8D01, 0x4DC0, 0x4C80, 0x8C41,
    0x4400, 0x84C1, 0x8581, 0x4540, 0x8701, 0x47C0, 0x4680, 0x8641,
    0x8201, 0x42C0, 0x4380, 0x8341, 0x4100, 0x81C1, 0x8081, 0x4040
};

ModbusParser::ModbusParser(QObject *parent)
    : QObject(parent)
    , m_regConfig(nullptr)
{
    m_parseTimer = new QTimer(this);
    m_parseTimer->setInterval(50);
    connect(m_parseTimer, &QTimer::timeout, this, &ModbusParser::tryParseFrames);
    m_parseTimer->start();
}

void ModbusParser::setRegisterConfig(RegisterConfig *config)
{
    m_regConfig = config;
}

quint16 ModbusParser::calculateCRC16(const QByteArray &data)
{
    quint16 crc = 0xFFFF;
    for (int i = 0; i < data.size(); ++i) {
        quint8 idx = static_cast<quint8>(crc ^ static_cast<quint8>(data.at(i)));
        crc = (crc >> 8) ^ crcTable[idx];
    }
    return crc;
}

bool ModbusParser::verifyCRC(const QByteArray &frame) const
{
    if (frame.size() < 4) return false;
    
    int len = frame.size();
    quint16 received = static_cast<quint16>(
        (static_cast<quint8>(frame.at(len - 2))) |
        (static_cast<quint8>(frame.at(len - 1)) << 8)
    );
    quint16 calculated = calculateCRC16(frame.left(len - 2));
    return received == calculated;
}

bool ModbusParser::isValidFunctionCode(quint8 funcCode) const
{
    if (funcCode & 0x80) {
        quint8 baseFc = funcCode & 0x7F;
        return (baseFc >= 0x01 && baseFc <= 0x06) || 
               baseFc == 0x0F || baseFc == 0x10 || baseFc == 0x17;
    }
    
    switch (funcCode) {
    case 0x01: case 0x02: case 0x03: case 0x04:
    case 0x05: case 0x06: case 0x0F: case 0x10: case 0x17:
        return true;
    default:
        return false;
    }
}

bool ModbusParser::quickFormatCheck(const QByteArray &buffer, int frameLength, QString &errorReason) const
{
    if (buffer.size() < frameLength || frameLength < 4) {
        errorReason = "帧长度不足";
        return false;
    }
    
    quint8 addr = static_cast<quint8>(buffer.at(0));
    if (addr > 247) {
        errorReason = QString("格式错误: 无效从站地址 %1 (保留地址 248-255)").arg(addr);
        return false;
    }
    
    quint8 funcCode = static_cast<quint8>(buffer.at(1));
    if (!isValidFunctionCode(funcCode)) {
        errorReason = QString("格式错误: 未知功能码 0x%1").arg(funcCode, 2, 16, QChar('0'));
        return false;
    }
    
    if (funcCode & 0x80) {
        if (frameLength != 5) {
            errorReason = QString("格式错误: 异常响应帧长度应为 5，实际 %1").arg(frameLength);
            return false;
        }
    } else {
        switch (funcCode) {
        case 0x03: case 0x04:
            if (frameLength > 5 && buffer.size() >= 3) {
                quint8 byteCount = static_cast<quint8>(buffer.at(2));
                int expectedLen = 3 + byteCount + 2;
                if (frameLength == expectedLen) {
                    if (byteCount % 2 != 0) {
                        errorReason = QString("格式错误: 寄存器字节数 %1 应为偶数").arg(byteCount);
                        return false;
                    }
                    if (byteCount == 0 || byteCount > 250) {
                        errorReason = QString("格式错误: 字节数 %1 超出有效范围 (1-250)").arg(byteCount);
                        return false;
                    }
                }
            }
            break;
        case 0x0F: case 0x10:
            if (frameLength > 9 && buffer.size() >= 7) {
                quint8 byteCount = static_cast<quint8>(buffer.at(6));
                int expectedLen = 7 + byteCount + 2;
                if (frameLength == expectedLen) {
                    if (byteCount == 0 || byteCount > 250) {
                        errorReason = QString("格式错误: 字节数 %1 超出有效范围 (1-250)").arg(byteCount);
                        return false;
                    }
                }
            }
            break;
        default:
            break;
        }
    }
    
    return true;
}

QByteArray ModbusParser::buildFrame(quint8 slaveAddr, quint8 funcCode, const QByteArray &data)
{
    QByteArray frame;
    frame.append(static_cast<char>(slaveAddr));
    frame.append(static_cast<char>(funcCode));
    frame.append(data);

    quint16 crc = calculateCRC16(frame);
    frame.append(static_cast<char>(crc & 0xFF));
    frame.append(static_cast<char>((crc >> 8) & 0xFF));
    return frame;
}

void ModbusParser::appendRawData(const QByteArray &data, const QDateTime &receiveTime)
{
    m_buffer.append(data);
    for (int i = 0; i < data.size(); ++i) {
        m_bufferTimestamps.append(receiveTime);
    }
}

void ModbusParser::appendRawData(const QByteArray &data)
{
    appendRawData(data, QDateTime::currentDateTime());
}

void ModbusParser::clearBuffer()
{
    m_buffer.clear();
    m_bufferTimestamps.clear();
    m_requestContexts.clear();
}

void ModbusParser::tryParseFrames()
{
    if (m_buffer.isEmpty()) return;

    int maxAttempts = 10;
    while (!m_buffer.isEmpty() && maxAttempts-- > 0) {
        ModbusFrame frame;
        if (extractFrame(m_buffer, frame)) {
            emit frameParsed(frame);
        } else {
            break;
        }
    }
}

/**
 * 帧边界判定：格式推导 + CRC 辅助甄别
 * 
 * 由于 Modbus RTU 请求帧和响应帧格式不同，仅靠格式无法唯一确定边界。
 * 策略：
 * 1. 根据功能码推导所有可能的帧长度（请求格式/响应格式）
 * 2. 使用 CRC 验证来甄别哪个候选长度是正确的帧边界
 * 3. CRC 验证通过的即为正确的帧长度
 * 
 * 返回值:
 * • > 0: 确定的帧长度
 * • 0: 数据不足，需要等待更多数据
 * • -1: 格式错误，应丢弃首字节
 */
int ModbusParser::calculateFrameLengthByFormat(const QByteArray &buffer, ModbusFrameType &outFrameType) const
{
    if (buffer.size() < 4) return 0;  // 最小帧长度
    
    quint8 addr = static_cast<quint8>(buffer.at(0));
    quint8 funcCode = static_cast<quint8>(buffer.at(1));
    
    // 地址检查
    if (addr > 247) {
        return -1;  // 无效地址，丢弃
    }
    
    // 功能码检查
    if (!isValidFunctionCode(funcCode)) {
        return -1;  // 无效功能码，丢弃
    }
    
    // 异常响应：固定 5 字节
    if (funcCode & 0x80) {
        if (buffer.size() >= 5 && verifyCRC(buffer.left(5))) {
            outFrameType = ModbusFrameType::Exception;
            return 5;
        }
        if (buffer.size() < 5) return 0;
        return -1;  // CRC 错误
    }
    
    // 收集所有可能的帧长度
    QList<QPair<int, ModbusFrameType>> candidates;
    
    switch (funcCode) {
    case 0x01:  // 读线圈
    case 0x02:  // 读离散输入
    case 0x03:  // 读保持寄存器
    case 0x04:  // 读输入寄存器
        // 请求帧：固定 8 字节
        candidates.append(qMakePair(8, ModbusFrameType::Request));
        // 响应帧：可变长度
        if (buffer.size() >= 3) {
            quint8 byteCount = static_cast<quint8>(buffer.at(2));
            if (byteCount > 0 && byteCount <= 250) {
                int respLen = 3 + byteCount + 2;
                // 对于 0x03/0x04，字节数应为偶数
                if ((funcCode == 0x01 || funcCode == 0x02) || (byteCount % 2 == 0)) {
                    candidates.append(qMakePair(respLen, ModbusFrameType::Response));
                }
            }
        }
        break;
        
    case 0x05:  // 写单个线圈
    case 0x06:  // 写单个寄存器
        // 请求和响应格式相同：固定 8 字节
        candidates.append(qMakePair(8, ModbusFrameType::Request));
        break;
        
    case 0x0F:  // 写多个线圈
    case 0x10:  // 写多个寄存器
        // 响应帧：固定 8 字节
        candidates.append(qMakePair(8, ModbusFrameType::Response));
        // 请求帧：可变长度
        if (buffer.size() >= 7) {
            quint8 byteCount = static_cast<quint8>(buffer.at(6));
            if (byteCount > 0 && byteCount <= 250) {
                int reqLen = 7 + byteCount + 2;
                candidates.append(qMakePair(reqLen, ModbusFrameType::Request));
            }
        }
        break;
        
    case 0x17:  // 读/写多个寄存器
        // 响应帧：可变长度
        if (buffer.size() >= 3) {
            quint8 byteCount = static_cast<quint8>(buffer.at(2));
            if (byteCount > 0 && byteCount <= 250 && (byteCount % 2 == 0)) {
                int respLen = 3 + byteCount + 2;
                candidates.append(qMakePair(respLen, ModbusFrameType::Response));
            }
        }
        // 请求帧：可变长度
        if (buffer.size() >= 11) {
            quint8 writeByteCount = static_cast<quint8>(buffer.at(10));
            if (writeByteCount > 0 && writeByteCount <= 250) {
                int reqLen = 11 + writeByteCount + 2;
                candidates.append(qMakePair(reqLen, ModbusFrameType::Request));
            }
        }
        break;
        
    default:
        candidates.append(qMakePair(8, ModbusFrameType::Unknown));
        break;
    }
    
    // 按长度从小到大排序，优先尝试较短的帧
    std::sort(candidates.begin(), candidates.end(), 
              [](const QPair<int, ModbusFrameType> &a, const QPair<int, ModbusFrameType> &b) {
                  return a.first < b.first;
              });
    
    // 尝试每种可能的长度，使用 CRC 验证
    for (const auto &candidate : candidates) {
        int len = candidate.first;
        ModbusFrameType type = candidate.second;
        
        if (buffer.size() >= len && len >= 4) {
            if (verifyCRC(buffer.left(len))) {
                outFrameType = type;
                return len;
            }
        }
    }
    
    // 检查是否需要等待更多数据
    int maxLen = 0;
    for (const auto &candidate : candidates) {
        if (candidate.first > maxLen) maxLen = candidate.first;
    }
    
    if (buffer.size() < maxLen) {
        return 0;  // 等待更多数据
    }
    
    // 所有候选长度都 CRC 失败，但数据足够
    // 返回最短的候选长度，让上层处理 CRC 错误
    if (!candidates.isEmpty()) {
        outFrameType = candidates.first().second;
        return candidates.first().first;
    }
    
    return -1;  // 格式错误
}

bool ModbusParser::extractFrame(QByteArray &buffer, ModbusFrame &frame)
{
    if (buffer.size() < 4) return false;

    // 检查从站地址合法性
    quint8 addr = static_cast<quint8>(buffer.at(0));
    if (addr > 247) {
        frame.timestamp = m_bufferTimestamps.isEmpty() ? 
                          QDateTime::currentDateTime() : m_bufferTimestamps.first();
        frame.rawData = buffer.left(1);
        frame.isValid = false;
        frame.errorType = FrameErrorType::FormatError;
        frame.errorReason = QString("无效从站地址: %1 (保留地址)").arg(addr);
        buffer.remove(0, 1);
        if (!m_bufferTimestamps.isEmpty()) {
            m_bufferTimestamps.removeFirst();
        }
        emit logMessage(QString("[%1] 跳过无效字节: 0x%2 (保留地址)")
                        .arg(frame.timestamp.toString("HH:mm:ss.zzz"))
                        .arg(addr, 2, 16, QChar('0')));
        return true;
    }

    // 帧边界判定：格式推导 + CRC 辅助甄别
    ModbusFrameType frameType = ModbusFrameType::Unknown;
    int frameLength = calculateFrameLengthByFormat(buffer, frameType);
    
    if (frameLength < 0) {
        // 格式错误，丢弃首字节，提供详细错误原因
        frame.timestamp = m_bufferTimestamps.isEmpty() ? 
                          QDateTime::currentDateTime() : m_bufferTimestamps.first();
        frame.rawData = buffer.left(1);
        frame.isValid = false;
        frame.errorType = FrameErrorType::FormatError;
        
        // 提供更详细的错误原因
        quint8 byte0 = static_cast<quint8>(buffer.at(0));
        quint8 byte1 = buffer.size() >= 2 ? static_cast<quint8>(buffer.at(1)) : 0;
        
        if (byte0 > 247) {
            frame.errorReason = QString("无效从站地址 0x%1 (保留地址 248-255)")
                .arg(byte0, 2, 16, QChar('0'));
        } else if (buffer.size() >= 2 && !isValidFunctionCode(byte1)) {
            frame.errorReason = QString("未知功能码 0x%1 (支持: 01-06, 0F, 10, 17)")
                .arg(byte1, 2, 16, QChar('0'));
        } else {
            frame.errorReason = QString("帧格式无法识别 (首字节: 0x%1)")
                .arg(byte0, 2, 16, QChar('0'));
        }
        
        buffer.remove(0, 1);
        if (!m_bufferTimestamps.isEmpty()) {
            m_bufferTimestamps.removeFirst();
        }
        return true;
    }
    
    if (frameLength == 0) {
        // 数据不足，等待更多数据
        if (buffer.size() > 256) {
            // 缓冲区过大，丢弃首字节，提供详细原因
            frame.timestamp = m_bufferTimestamps.isEmpty() ? 
                              QDateTime::currentDateTime() : m_bufferTimestamps.first();
            frame.rawData = buffer.left(1);
            frame.isValid = false;
            frame.errorType = FrameErrorType::FormatError;
            
            quint8 funcCode = buffer.size() >= 2 ? static_cast<quint8>(buffer.at(1)) : 0;
            frame.errorReason = QString("缓冲区溢出 (>256字节)，无法确定帧边界 (FC=0x%1)")
                .arg(funcCode, 2, 16, QChar('0'));
            
            buffer.remove(0, 1);
            if (!m_bufferTimestamps.isEmpty()) {
                m_bufferTimestamps.removeFirst();
            }
            return true;
        }
        return false;
    }

    if (buffer.size() < frameLength) {
        return false;
    }

    // 提取帧
    QByteArray rawFrame = buffer.left(frameLength);
    frame.timestamp = m_bufferTimestamps.isEmpty() ? 
                      QDateTime::currentDateTime() : m_bufferTimestamps.first();
    frame.rawData = rawFrame;
    frame.slaveAddress = static_cast<quint8>(rawFrame.at(0));
    frame.functionCode = static_cast<quint8>(rawFrame.at(1));
    frame.frameType = frameType;
    frame.dataPayload = rawFrame.mid(2, frameLength - 4);

    // ═══════════════════════════════════════════════════════════════
    // 有效性判定：先格式校验，后 CRC 校验（分离统计）
    // ═══════════════════════════════════════════════════════════════
    
    // 阶段1: 格式校验
    QString formatError;
    if (!quickFormatCheck(rawFrame, frameLength, formatError)) {
        frame.isValid = false;
        frame.errorType = FrameErrorType::FormatError;
        frame.errorReason = formatError;
        
        buffer.remove(0, frameLength);
        for (int i = 0; i < frameLength && !m_bufferTimestamps.isEmpty(); ++i) {
            m_bufferTimestamps.removeFirst();
        }
        
        emit logMessage(QString("[%1] 格式校验失败: %2")
                        .arg(frame.timestamp.toString("HH:mm:ss.zzz"))
                        .arg(formatError));
        return true;
    }

    // 阶段2: CRC 校验（仅在格式正确后执行）
    frame.crcReceived = static_cast<quint16>(
        (static_cast<quint8>(rawFrame.at(frameLength - 2))) |
        (static_cast<quint8>(rawFrame.at(frameLength - 1)) << 8)
    );
    frame.crcCalculated = calculateCRC16(rawFrame.left(frameLength - 2));

    if (frame.crcReceived == frame.crcCalculated) {
        frame.isValid = true;
        frame.errorType = FrameErrorType::None;
        frame.errorReason.clear();
        parseRegisters(frame);
        
        if (frame.frameType == ModbusFrameType::Request) {
            saveRequestContext(frame);
        } else if (frame.frameType == ModbusFrameType::Response) {
            applyRequestContext(frame);
        }
    } else {
        frame.isValid = false;
        frame.errorType = FrameErrorType::CrcError;
        frame.errorReason = QString("CRC 校验失败 (收到: 0x%1, 计算: 0x%2)")
            .arg(frame.crcReceived, 4, 16, QChar('0'))
            .arg(frame.crcCalculated, 4, 16, QChar('0'));
    }

    buffer.remove(0, frameLength);
    for (int i = 0; i < frameLength && !m_bufferTimestamps.isEmpty(); ++i) {
        m_bufferTimestamps.removeFirst();
    }

    QString typeStr;
    switch (frameType) {
    case ModbusFrameType::Request:   typeStr = "请求"; break;
    case ModbusFrameType::Response:  typeStr = "响应"; break;
    case ModbusFrameType::Exception: typeStr = "异常"; break;
    default:                         typeStr = "未知"; break;
    }

    emit logMessage(QString("[%1] 帧解析: 地址=%2, 功能码=0x%3, 类型=%4, %5")
                    .arg(frame.timestamp.toString("HH:mm:ss.zzz"))
                    .arg(frame.slaveAddress)
                    .arg(frame.functionCode, 2, 16, QChar('0'))
                    .arg(typeStr)
                    .arg(frame.isValid ? "有效" : frame.errorReason));

    return true;
}

void ModbusParser::parseRegisters(ModbusFrame &frame)
{
    quint8 fc = frame.functionCode;
    ModbusFrameType type = frame.frameType;

    if (fc & 0x80) {
        if (frame.dataPayload.size() >= 1) {
            frame.quantity = static_cast<quint8>(frame.dataPayload.at(0));
        }
        return;
    }

    switch (fc) {
    case 0x01:
    case 0x02:
        if (type == ModbusFrameType::Request && frame.dataPayload.size() >= 4) {
            frame.startAddress = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(0)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(1))
            );
            frame.quantity = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(2)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(3))
            );
        } else if (type == ModbusFrameType::Response && frame.dataPayload.size() >= 1) {
            frame.quantity = static_cast<quint8>(frame.dataPayload.at(0));
        }
        break;

    case 0x03:
    case 0x04:
        if (type == ModbusFrameType::Request && frame.dataPayload.size() >= 4) {
            frame.startAddress = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(0)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(1))
            );
            frame.quantity = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(2)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(3))
            );
        } else if (type == ModbusFrameType::Response && frame.dataPayload.size() >= 1) {
            quint8 byteCount = static_cast<quint8>(frame.dataPayload.at(0));
            frame.quantity = byteCount;
            int regCount = byteCount / 2;
            for (int i = 0; i < regCount && (1 + i * 2 + 1) < frame.dataPayload.size(); ++i) {
                quint16 val = static_cast<quint16>(
                    (static_cast<quint8>(frame.dataPayload.at(1 + i * 2)) << 8) |
                     static_cast<quint8>(frame.dataPayload.at(1 + i * 2 + 1))
                );
                frame.registerValues.append(val);
            }
        }
        break;

    case 0x05:
    case 0x06:
        if (frame.dataPayload.size() >= 4) {
            frame.startAddress = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(0)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(1))
            );
            quint16 val = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(2)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(3))
            );
            frame.registerValues.append(val);
            frame.quantity = 1;
        }
        break;

    case 0x0F:
    case 0x10:
        if (type == ModbusFrameType::Response && frame.dataPayload.size() >= 4) {
            frame.startAddress = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(0)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(1))
            );
            frame.quantity = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(2)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(3))
            );
        } else if (type == ModbusFrameType::Request && frame.dataPayload.size() >= 5) {
            frame.startAddress = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(0)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(1))
            );
            frame.quantity = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(2)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(3))
            );
            quint8 byteCount = static_cast<quint8>(frame.dataPayload.at(4));
            
            if (fc == 0x10) {
                int regCount = byteCount / 2;
                for (int i = 0; i < regCount && (5 + i * 2 + 1) < frame.dataPayload.size(); ++i) {
                    quint16 val = static_cast<quint16>(
                        (static_cast<quint8>(frame.dataPayload.at(5 + i * 2)) << 8) |
                         static_cast<quint8>(frame.dataPayload.at(5 + i * 2 + 1))
                    );
                    frame.registerValues.append(val);
                }
            }
        }
        break;

    case 0x17:
        if (type == ModbusFrameType::Request && frame.dataPayload.size() >= 9) {
            frame.startAddress = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(0)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(1))
            );
            frame.quantity = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(2)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(3))
            );
            frame.writeStartAddress = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(4)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(5))
            );
            frame.writeQuantity = static_cast<quint16>(
                (static_cast<quint8>(frame.dataPayload.at(6)) << 8) |
                 static_cast<quint8>(frame.dataPayload.at(7))
            );
            quint8 writeByteCount = static_cast<quint8>(frame.dataPayload.at(8));
            
            int writeRegCount = writeByteCount / 2;
            for (int i = 0; i < writeRegCount && (9 + i * 2 + 1) < frame.dataPayload.size(); ++i) {
                quint16 val = static_cast<quint16>(
                    (static_cast<quint8>(frame.dataPayload.at(9 + i * 2)) << 8) |
                     static_cast<quint8>(frame.dataPayload.at(9 + i * 2 + 1))
                );
                frame.registerValues.append(val);
            }
        } else if (type == ModbusFrameType::Response && frame.dataPayload.size() >= 1) {
            quint8 byteCount = static_cast<quint8>(frame.dataPayload.at(0));
            frame.quantity = byteCount;
            int regCount = byteCount / 2;
            for (int i = 0; i < regCount && (1 + i * 2 + 1) < frame.dataPayload.size(); ++i) {
                quint16 val = static_cast<quint16>(
                    (static_cast<quint8>(frame.dataPayload.at(1 + i * 2)) << 8) |
                     static_cast<quint8>(frame.dataPayload.at(1 + i * 2 + 1))
                );
                frame.registerValues.append(val);
            }
        }
        break;

    default:
        break;
    }
}

void ModbusParser::saveRequestContextForSend(quint8 slaveAddr, quint8 funcCode,
                                              quint16 startAddr, quint16 quantity)
{
    if (funcCode != 0x03 && funcCode != 0x04 && funcCode != 0x01 && funcCode != 0x02) {
        return;
    }

    RequestContext ctx;
    ctx.slaveAddress = slaveAddr;
    ctx.functionCode = funcCode;
    ctx.startAddress = startAddr;
    ctx.quantity = quantity;
    ctx.timestamp = QDateTime::currentDateTime();
    ctx.valid = true;

    quint32 key = makeContextKey(slaveAddr, funcCode);
    m_requestContexts[key] = ctx;

    emit logMessage(QString("[上下文] 保存发送请求: 从站=%1, FC=0x%2, 起始=0x%3, 数量=%4")
                    .arg(ctx.slaveAddress)
                    .arg(ctx.functionCode, 2, 16, QChar('0'))
                    .arg(ctx.startAddress, 4, 16, QChar('0'))
                    .arg(ctx.quantity));
}

void ModbusParser::saveRequestContext(const ModbusFrame &frame)
{
    quint8 fc = frame.functionCode;
    if (fc != 0x03 && fc != 0x04 && fc != 0x01 && fc != 0x02) {
        return;
    }

    RequestContext ctx;
    ctx.slaveAddress = frame.slaveAddress;
    ctx.functionCode = frame.functionCode;
    ctx.startAddress = frame.startAddress;
    ctx.quantity = frame.quantity;
    ctx.timestamp = frame.timestamp;
    ctx.valid = true;

    quint32 key = makeContextKey(frame.slaveAddress, frame.functionCode);
    m_requestContexts[key] = ctx;

    emit logMessage(QString("[上下文] 保存请求: 从站=%1, FC=0x%2, 起始=0x%3, 数量=%4")
                    .arg(ctx.slaveAddress)
                    .arg(ctx.functionCode, 2, 16, QChar('0'))
                    .arg(ctx.startAddress, 4, 16, QChar('0'))
                    .arg(ctx.quantity));
}

void ModbusParser::applyRequestContext(ModbusFrame &frame)
{
    quint8 fc = frame.functionCode;
    if (fc != 0x03 && fc != 0x04 && fc != 0x01 && fc != 0x02) {
        return;
    }

    quint32 key = makeContextKey(frame.slaveAddress, frame.functionCode);
    if (m_requestContexts.contains(key)) {
        const RequestContext &ctx = m_requestContexts[key];
        
        qint64 elapsed = ctx.timestamp.msecsTo(frame.timestamp);
        if (elapsed >= 0 && elapsed < 10000) {
            frame.startAddress = ctx.startAddress;
            
            emit logMessage(QString("[上下文] 应用到响应: 从站=%1, FC=0x%2, 起始地址=0x%3")
                            .arg(frame.slaveAddress)
                            .arg(frame.functionCode, 2, 16, QChar('0'))
                            .arg(frame.startAddress, 4, 16, QChar('0')));
        } else {
            emit logMessage(QString("[上下文] 请求上下文已过期 (%1ms)，响应帧起始地址未知")
                            .arg(elapsed));
        }
    }
}
