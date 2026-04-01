#ifndef REGISTERCONFIG_H
#define REGISTERCONFIG_H

#include <QString>
#include <QMap>
#include <QList>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFile>

/**
 * @brief 单个寄存器的配置信息
 * 
 * 数值计算说明:
 *   实际值 = 原始值 / divisor (除数)
 * 
 * 示例:
 *   - divisor=1:   原始值 1000 -> 实际值 1000
 *   - divisor=10:  原始值 1000 -> 实际值 100.0
 *   - divisor=100: 原始值 1000 -> 实际值 10.00
 * 
 * String 类型说明:
 *   - 单寄存器: 将 16 位值解释为 2 个 ASCII 字符 (高字节在前)
 *   - 多寄存器: 设置 stringLength > 1，连续寄存器会被拼接成完整字符串
 *   - 例如: stringLength=4 表示从当前地址开始的 4 个连续寄存器组成一个 8 字符的字符串
 */
struct RegisterInfo {
    quint16 address;        // 寄存器地址
    QString name;           // 含义名称，如"电压"
    QString dataType;       // 数据类型: "int", "uint", "string"
    double  divisor;        // 除数 (实际值 = 原始值 / divisor)
    QString unit;           // 单位，如"V", "A"
    quint16 stringLength;   // 字符串长度 (仅 string 类型有效，表示占用的寄存器数量)

    RegisterInfo()
        : address(0), dataType("int"), divisor(1.0), stringLength(1) {}

    RegisterInfo(quint16 addr, const QString &n, const QString &dt, double div, const QString &u, quint16 strLen = 1)
        : address(addr), name(n), dataType(dt), divisor(div), unit(u), stringLength(strLen) {}
};

/**
 * @brief 寄存器配置管理器
 * 
 * 支持功能:
 * - 添加/删除/查询寄存器配置
 * - JSON 文件导入导出
 * - 根据配置格式化原始寄存器值
 * - 多寄存器字符串拼接
 */
class RegisterConfig
{
public:
    RegisterConfig();

    // 添加/更新寄存器配置
    void setRegister(quint16 address, const RegisterInfo &info);

    // 移除寄存器配置
    void removeRegister(quint16 address);

    // 查询是否有配置
    bool hasConfig(quint16 address) const;

    // 获取配置
    RegisterInfo getConfig(quint16 address) const;

    // 获取所有配置
    QMap<quint16, RegisterInfo> allConfigs() const;

    // 清空所有配置
    void clear();

    // 保存到 JSON 文件
    bool saveToFile(const QString &filePath) const;

    /**
     * @brief 从 JSON 文件加载配置
     * @param filePath 文件路径
     * @param errorMsg 可选的错误信息输出参数
     * @return true 成功，false 失败
     */
    bool loadFromFile(const QString &filePath, QString *errorMsg = nullptr);

    /**
     * @brief 根据配置解析原始寄存器值 (单寄存器)
     * @param address 寄存器地址
     * @param rawValue 原始 16 位值
     * @return 格式化后的字符串
     */
    QString formatValue(quint16 address, quint16 rawValue) const;

    /**
     * @brief 格式化多个连续寄存器的值
     * @param startAddress 起始寄存器地址
     * @param values 寄存器值列表
     * @return 格式化后的字符串列表
     * 
     * 此方法会自动处理多寄存器字符串拼接:
     * - 如果某个地址配置了 stringLength > 1，会将连续的寄存器值拼接成完整字符串
     * - 被拼接的寄存器不会单独输出
     */
    QStringList formatValues(quint16 startAddress, const QList<quint16> &values) const;

    /**
     * @brief 检查指定地址是否是某个多寄存器字符串的一部分（非起始地址）
     * @param address 要检查的地址
     * @return true 如果该地址是某个字符串的中间部分
     */
    bool isPartOfString(quint16 address) const;

private:
    /**
     * @brief 将多个寄存器值转换为 ASCII 字符串
     * @param values 寄存器值列表
     * @return ASCII 字符串
     */
    QString registersToString(const QList<quint16> &values) const;

    QMap<quint16, RegisterInfo> m_configs;
};

#endif // REGISTERCONFIG_H
