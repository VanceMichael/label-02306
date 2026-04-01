#include "registerconfig.h"
#include <QDebug>

// 支持的数据类型白名单
static const QStringList VALID_DATA_TYPES = {"int", "uint", "string"};

RegisterConfig::RegisterConfig()
{
}

void RegisterConfig::setRegister(quint16 address, const RegisterInfo &info)
{
    m_configs[address] = info;
}

void RegisterConfig::removeRegister(quint16 address)
{
    m_configs.remove(address);
}

bool RegisterConfig::hasConfig(quint16 address) const
{
    return m_configs.contains(address);
}

RegisterInfo RegisterConfig::getConfig(quint16 address) const
{
    return m_configs.value(address);
}

QMap<quint16, RegisterInfo> RegisterConfig::allConfigs() const
{
    return m_configs;
}

void RegisterConfig::clear()
{
    m_configs.clear();
}

bool RegisterConfig::saveToFile(const QString &filePath) const
{
    QJsonArray arr;
    for (auto it = m_configs.constBegin(); it != m_configs.constEnd(); ++it) {
        QJsonObject obj;
        obj["address"]      = it.value().address;
        obj["name"]         = it.value().name;
        obj["dataType"]     = it.value().dataType;
        obj["divisor"]      = it.value().divisor;
        obj["unit"]         = it.value().unit;
        obj["stringLength"] = it.value().stringLength;
        arr.append(obj);
    }

    QJsonDocument doc(arr);
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "RegisterConfig: 无法写入文件" << filePath;
        return false;
    }
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();
    qInfo() << "RegisterConfig: 配置已保存到" << filePath;
    return true;
}

bool RegisterConfig::loadFromFile(const QString &filePath, QString *errorMsg)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        QString msg = QString("无法打开文件: %1").arg(file.errorString());
        qWarning() << "RegisterConfig:" << msg;
        if (errorMsg) *errorMsg = msg;
        return false;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError parseErr;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseErr);
    if (parseErr.error != QJsonParseError::NoError) {
        QString msg = QString("JSON 解析错误: %1 (位置: %2)")
            .arg(parseErr.errorString())
            .arg(parseErr.offset);
        qWarning() << "RegisterConfig:" << msg;
        if (errorMsg) *errorMsg = msg;
        return false;
    }

    if (!doc.isArray()) {
        QString msg = "配置文件格式错误: 根元素必须是数组";
        qWarning() << "RegisterConfig:" << msg;
        if (errorMsg) *errorMsg = msg;
        return false;
    }

    m_configs.clear();
    QJsonArray arr = doc.array();
    for (int i = 0; i < arr.size(); ++i) {
        if (!arr.at(i).isObject()) {
            QString msg = QString("配置文件格式错误: 第 %1 项不是有效的对象").arg(i + 1);
            qWarning() << "RegisterConfig:" << msg;
            if (errorMsg) *errorMsg = msg;
            return false;
        }
        
        QJsonObject obj = arr.at(i).toObject();
        RegisterInfo info;
        
        // ═══════════════════════════════════════════════════════════════
        // address 校验：范围 0-65535，拒绝负数和超范围值
        // ═══════════════════════════════════════════════════════════════
        if (!obj.contains("address")) {
            QString msg = QString("配置文件格式错误: 第 %1 项缺少 address 字段").arg(i + 1);
            qWarning() << "RegisterConfig:" << msg;
            if (errorMsg) *errorMsg = msg;
            return false;
        }
        int addrValue = obj["address"].toInt(-1);
        if (addrValue < 0 || addrValue > 65535) {
            QString msg = QString("配置文件格式错误: 第 %1 项 address=%2 超出有效范围 (0-65535)")
                .arg(i + 1).arg(addrValue);
            qWarning() << "RegisterConfig:" << msg;
            if (errorMsg) *errorMsg = msg;
            return false;
        }
        info.address = static_cast<quint16>(addrValue);
        
        // ═══════════════════════════════════════════════════════════════
        // name 校验：必须非空
        // ═══════════════════════════════════════════════════════════════
        info.name = obj["name"].toString().trimmed();
        if (info.name.isEmpty()) {
            QString msg = QString("配置文件格式错误: 第 %1 项 name 不能为空").arg(i + 1);
            qWarning() << "RegisterConfig:" << msg;
            if (errorMsg) *errorMsg = msg;
            return false;
        }
        
        // ═══════════════════════════════════════════════════════════════
        // dataType 校验：白名单 (int/uint/string)
        // ═══════════════════════════════════════════════════════════════
        info.dataType = obj["dataType"].toString("int").toLower().trimmed();
        if (!VALID_DATA_TYPES.contains(info.dataType)) {
            QString msg = QString("配置文件格式错误: 第 %1 项 dataType=\"%2\" 无效，支持: int, uint, string")
                .arg(i + 1).arg(info.dataType);
            qWarning() << "RegisterConfig:" << msg;
            if (errorMsg) *errorMsg = msg;
            return false;
        }
        
        // ═══════════════════════════════════════════════════════════════
        // divisor 校验：范围 0.001-100000
        // ═══════════════════════════════════════════════════════════════
        if (obj.contains("divisor")) {
            info.divisor = obj["divisor"].toDouble(1.0);
        } else {
            // 兼容旧配置文件的 scaleFactor 字段
            info.divisor = obj["scaleFactor"].toDouble(1.0);
        }
        if (info.divisor < 0.001 || info.divisor > 100000) {
            QString msg = QString("配置文件格式错误: 第 %1 项 divisor=%2 超出有效范围 (0.001-100000)")
                .arg(i + 1).arg(info.divisor);
            qWarning() << "RegisterConfig:" << msg;
            if (errorMsg) *errorMsg = msg;
            return false;
        }
        
        info.unit = obj["unit"].toString();
        
        // ═══════════════════════════════════════════════════════════════
        // stringLength 校验：范围 1-64，且不能导致地址溢出
        // ═══════════════════════════════════════════════════════════════
        int strLen = obj["stringLength"].toInt(1);
        if (strLen < 1 || strLen > 64) {
            QString msg = QString("配置文件格式错误: 第 %1 项 stringLength=%2 超出有效范围 (1-64)")
                .arg(i + 1).arg(strLen);
            qWarning() << "RegisterConfig:" << msg;
            if (errorMsg) *errorMsg = msg;
            return false;
        }
        // 溢出保护：确保 address + stringLength - 1 不超过 65535
        if (info.dataType == "string" && strLen > 1) {
            quint32 endAddr = static_cast<quint32>(info.address) + strLen - 1;
            if (endAddr > 65535) {
                QString msg = QString("配置文件格式错误: 第 %1 项 address=%2 + stringLength=%3 超出寄存器地址范围")
                    .arg(i + 1).arg(info.address).arg(strLen);
                qWarning() << "RegisterConfig:" << msg;
                if (errorMsg) *errorMsg = msg;
                return false;
            }
        }
        info.stringLength = static_cast<quint16>(strLen);
        
        m_configs[info.address] = info;
    }

    qInfo() << "RegisterConfig: 已加载" << m_configs.size() << "条配置";
    if (errorMsg) errorMsg->clear();
    return true;
}

bool RegisterConfig::isPartOfString(quint16 address) const
{
    for (auto it = m_configs.constBegin(); it != m_configs.constEnd(); ++it) {
        const RegisterInfo &info = it.value();
        if (info.dataType == "string" && info.stringLength > 1) {
            quint16 startAddr = info.address;
            // 使用 quint32 避免溢出
            quint32 endAddr = static_cast<quint32>(startAddr) + info.stringLength - 1;
            // 确保 endAddr 不超过 65535（加载时已校验，这里双重保护）
            if (endAddr > 65535) endAddr = 65535;
            if (address > startAddr && address <= static_cast<quint16>(endAddr)) {
                return true;
            }
        }
    }
    return false;
}

QString RegisterConfig::registersToString(const QList<quint16> &values) const
{
    QString result;
    for (quint16 val : values) {
        char hi = static_cast<char>((val >> 8) & 0xFF);
        char lo = static_cast<char>(val & 0xFF);
        if (hi >= 0x20 && hi <= 0x7E) result += hi;
        else if (hi != 0x00) result += '.';
        if (lo >= 0x20 && lo <= 0x7E) result += lo;
        else if (lo != 0x00) result += '.';
    }
    return result.trimmed();
}

QString RegisterConfig::formatValue(quint16 address, quint16 rawValue) const
{
    if (isPartOfString(address)) {
        return QString();
    }

    // 未配置的寄存器：只显示原始值 (hex + dec)
    if (!m_configs.contains(address)) {
        return QString("0x%1 (%2)")
            .arg(rawValue, 4, 16, QChar('0')).toUpper()
            .arg(rawValue);
    }

    const RegisterInfo &info = m_configs[address];

    // 已配置的寄存器：同时显示原始值和可视化值
    // 格式: "可视化值 [名称] (原始: 0xHHHH=DDD)"
    
    if (info.dataType == "string") {
        char hi = static_cast<char>((rawValue >> 8) & 0xFF);
        char lo = static_cast<char>(rawValue & 0xFF);
        QString str;
        if (hi >= 0x20 && hi <= 0x7E) str += hi;
        if (lo >= 0x20 && lo <= 0x7E) str += lo;
        return QString("\"%1\" [%2] (0x%3=%4)")
            .arg(str)
            .arg(info.name)
            .arg(rawValue, 4, 16, QChar('0')).toUpper()
            .arg(rawValue);
    }

    // 计算实际值: 实际值 = 原始值 / divisor
    double actualValue = 0.0;
    if (info.dataType == "int") {
        qint16 signedVal = static_cast<qint16>(rawValue);
        actualValue = static_cast<double>(signedVal) / info.divisor;
    } else {
        // uint (已通过白名单校验，不会有其他类型)
        actualValue = static_cast<double>(rawValue) / info.divisor;
    }

    // 格式化可视化值
    QString visualValue;
    if (info.divisor == 1.0) {
        // 无缩放，显示整数
        visualValue = QString::number(static_cast<int>(actualValue));
    } else {
        // 有缩放，根据 divisor 计算需要的小数位数
        int decimals = 0;
        double d = info.divisor;
        while (d >= 10.0 && decimals < 6) {
            d /= 10.0;
            decimals++;
        }
        if (decimals == 0 && info.divisor != 1.0) {
            decimals = 1;
        }
        visualValue = QString::number(actualValue, 'f', decimals);
        // 移除尾部多余的 0（但保留至少 1 位小数）
        if (visualValue.contains('.')) {
            while (visualValue.endsWith('0') && !visualValue.endsWith(".0")) {
                visualValue.chop(1);
            }
        }
    }

    if (!info.unit.isEmpty()) {
        visualValue += info.unit;
    }

    // 返回: "可视化值 [名称] (0xHHHH=DDD)"
    return QString("%1 [%2] (0x%3=%4)")
        .arg(visualValue)
        .arg(info.name)
        .arg(rawValue, 4, 16, QChar('0')).toUpper()
        .arg(rawValue);
}

QStringList RegisterConfig::formatValues(quint16 startAddress, const QList<quint16> &values) const
{
    QStringList results;
    int i = 0;
    
    while (i < values.size()) {
        quint16 currentAddr = startAddress + i;
        
        if (isPartOfString(currentAddr)) {
            i++;
            continue;
        }
        
        if (m_configs.contains(currentAddr)) {
            const RegisterInfo &info = m_configs[currentAddr];
            
            if (info.dataType == "string" && info.stringLength > 1) {
                // 多寄存器字符串拼接
                QList<quint16> strValues;
                QStringList rawHexList;
                for (int j = 0; j < info.stringLength && (i + j) < values.size(); ++j) {
                    strValues.append(values[i + j]);
                    rawHexList.append(QString("0x%1").arg(values[i + j], 4, 16, QChar('0')).toUpper());
                }
                QString str = registersToString(strValues);
                // 格式: "字符串" [名称] (原始: 0xHHHH, 0xHHHH, ...)
                results.append(QString("\"%1\" [%2] (%3)")
                    .arg(str)
                    .arg(info.name)
                    .arg(rawHexList.join(", ")));
                i += info.stringLength;
                continue;
            }
        }
        
        QString formatted = formatValue(currentAddr, values[i]);
        if (!formatted.isEmpty()) {
            results.append(formatted);
        }
        i++;
    }
    
    return results;
}
