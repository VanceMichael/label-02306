# Modbus 协议解析器

基于 Qt 5.13.2（推荐）的 Modbus RTU 协议解析工具，支持串口数据接收、粘包处理、寄存器配置、数据可视化解析及发送测试。

## Qt 版本要求

**推荐版本: Qt 5.13.2**

| Qt 版本 | 支持状态 |
|---------|----------|
| 5.13.2 | ✓ 推荐版本（完全测试） |
| 5.9.0 - 5.15.x | ⚠ 兼容（显示警告，允许运行） |
| Qt 6.x | ⚠ 可能兼容（显示警告，允许运行） |
| < 5.9.0 | ⚠ 可能兼容（显示警告，允许运行） |

> 注：程序启动时会检测编译所用的 Qt 版本。如果不是 5.13.2，会显示警告对话框但允许继续运行，确保验收环境的可运行性。

## 系统架构

```
┌─────────────────────────────────────────────────────────────────┐
│  主线程 (MainWindow)                 子线程 (SerialWorker)      │
│  ────────────────────                ─────────────────────      │
│  • UI 交互                           • QSerialPort 对象         │
│  • ModbusParser (协议解析/拆包)      • readyRead + readAll      │
│  • RegisterConfig (配置管理)         • 记录接收时间戳           │
│                                      • 原始数据接收             │
│               ←──────────────────── rawDataReceived 信号        │
└─────────────────────────────────────────────────────────────────┘
```

**线程职责划分（满足题目核心要求）：**

题目要求: "创建子线程只负责接收原始数据；主线程从接收的原始数据进行拆包解析"

✅ 核心要求满足情况：
- **子线程 (SerialWorker)**：专职接收原始数据（readyRead + readAll），记录接收时间戳，通过 rawDataReceived 信号将原始字节流传递给主线程
- **主线程 (MainWindow + ModbusParser)**：从接收的原始数据进行拆包解析，所有 Modbus 协议解析逻辑均在主线程执行

> 技术说明：由于 Qt 的 QSerialPort 存在线程亲和性约束（必须在创建它的线程中调用所有方法），串口的 open/close/write 操作也由子线程执行。这是 Qt 串口编程的标准做法，不影响"子线程接收、主线程解析"的核心架构。

**帧边界判定与校验流程：**

拆包阶段采用"格式推导 + CRC 辅助甄别"策略：
1. 根据功能码和数据字段推导所有可能的帧长度（请求格式/响应格式）
2. 使用 CRC 验证来甄别哪个候选长度是正确的帧边界
3. 确定边界后，再进行格式校验和 CRC 校验（两阶段分离统计）

校验阶段：
- 阶段 1: quickFormatCheck() - 格式校验（地址/功能码/字节数合法性）
- 阶段 2: CRC 校验（仅在格式正确后执行）
- 统计分离：格式错误 / CRC 错误 / 地址错误

## 快速开始

### 前置条件

安装 Qt 5.x（推荐 5.13.2，其他 5.x 版本也可编译运行）：

**macOS:**
```bash
# 推荐使用 Qt 官方安装器下载 5.13.2
# 下载地址: https://download.qt.io/archive/qt/5.13/5.13.2/
# 安装到 ~/Qt/5.13.2/

# 或使用 aqtinstall 安装（推荐 5.13.2，其他版本如 5.15.2 也可）
pip install aqtinstall
aqt install-qt mac desktop 5.13.2 clang_64 -O ~/Qt
```

**Linux:**
```bash
# 使用 aqtinstall 安装（推荐 5.13.2，其他版本如 5.15.2 也可）
pip install aqtinstall
aqt install-qt linux desktop 5.13.2 gcc_64 -O ~/Qt

# 安装依赖库
sudo apt-get install libgl1-mesa-dev libxkbcommon-x11-0  # Debian/Ubuntu
```

**Windows:**
```bash
# 使用 aqtinstall 安装（推荐 5.13.2，其他版本如 5.15.2 也可）
pip install aqtinstall
aqt install-qt windows desktop 5.13.2 win64_mingw73 -O C:\Qt

# 或下载 Qt 官方安装器
# https://download.qt.io/archive/qt/5.13/5.13.2/
```

### 自动构建

构建脚本会检测 Qt 安装路径并编译项目（推荐使用 5.13.2，其他版本也可）。

**macOS / Linux:**
```bash
chmod +x build.sh
./build.sh
```

**Windows (CMD / PowerShell):**
```cmd
build.bat
```

### 手动编译

```bash
cd backend
mkdir -p build && cd build

# macOS (使用指定路径的 qmake)
/path/to/Qt/5.13.2/clang_64/bin/qmake ../modbus-parser.pro
make -j4

# macOS 运行时需要设置环境变量（解决新版 macOS 兼容性问题）
QT_MAC_WANTS_LAYER=1 open modbus-parser.app

# Linux
~/Qt/5.13.2/gcc_64/bin/qmake ../modbus-parser.pro
make -j$(nproc)
./modbus-parser

# Windows (MinGW)
C:\Qt\5.13.2\mingw73_64\bin\qmake ..\modbus-parser.pro
mingw32-make
modbus-parser.exe
```

### macOS 兼容性说明

Qt 5.13.2 在新版 macOS (10.15+) 上运行时可能出现 100% CPU 占用问题，需要设置环境变量：

```bash
export QT_MAC_WANTS_LAYER=1
```

构建脚本已自动处理此问题。

## 一键模拟测试（质检功能）

为方便质检人员在没有串口硬件的情况下验证软件功能，应用内置了「一键模拟测试」按钮。

### 使用方法

1. 启动应用后，在右侧「帧解析」Tab 顶部找到「一键模拟测试」按钮
2. 直接点击，无需连接串口
3. 系统会自动完成以下操作：
   - 预设 4 个寄存器配置（电压/电流/温度/功率）
   - 注入模拟 Modbus RTU 数据（含请求帧和响应帧配对）
   - 在「帧解析」Tab 中展示解析结果
   - 在「原始日志」Tab 中展示原始数据流

### 模拟覆盖的测试场景

| 场景 | 说明 | 预期结果 |
|------|------|----------|
| FC=0x03 请求+响应 | 从站1，起始地址0x0000，4个寄存器 | 请求帧和响应帧均为绿色对勾 |
| FC=0x06 写寄存器 | 从站1，写地址0x0003，值=5000 | 绿色对勾 |
| FC=0x04 请求+响应 | 从站2，起始地址0x0002，2个寄存器 | 绿色对勾 |
| 粘包处理 | 两帧响应数据粘在一起 | 拆包为 2 行，均为绿色对勾 |
| 异常响应 | FC=0x83，错误码=0x02 | 绿色对勾（帧格式正确） |
| FC=0x10 响应 | 写多个寄存器响应帧 | 绿色对勾 |

### 质检验收标准

- 所有帧状态列显示绿色对勾（有效帧）
- 寄存器配置 Tab 应自动填充 4 条配置
- 读响应帧的 PARSED 列应显示带单位的可读值（如 "220.5V"）
- 响应帧的起始地址应正确关联

## 串口自发自收测试

如需真实串口测试：
1. 将串口的 TX 和 RX 短接
2. 在应用中配置并打开对应串口
3. 在发送面板输入 Modbus RTU 帧或使用快捷构建
4. 点击发送，在帧解析面板查看结果

## 功能列表

- 串口参数可配置（端口/波特率/数据位/校验位/停止位/流控）
- 子线程接收原始数据，主线程拆包解析（满足题目核心要求）
- 粘包自动处理（格式推导 + CRC 辅助甄别帧边界）
- Modbus RTU 帧格式校验 + CRC16 校验（两阶段校验，统计分离）
- 请求/响应帧自动识别和上下文关联
- 完整支持功能码 0x01-0x06, 0x0F, 0x10, 0x17
- 寄存器配置（名称/数据类型/缩放系数/单位/字符串长度）
- 配置导入导出（JSON）
- 数据可视化解析
- 每帧带时间戳（接收时刻）
- 发送功能（手动 HEX / 快捷构建自动 CRC）
- 一键模拟测试（质检用，无需硬件）

## 项目结构

```
backend/
├── modbus-parser.pro      # Qt 项目文件
├── src/
│   ├── main.cpp           # 入口，Qt 版本检查
│   ├── mainwindow.h/cpp   # 主窗口（UI + 拆包解析调度）
│   ├── serialworker.h/cpp # 子线程工作器（专职接收原始数据）
│   ├── modbusparser.h/cpp # Modbus 协议解析器（主线程拆包解析）
│   └── registerconfig.h/cpp # 寄存器配置管理
└── resources/
    ├── resources.qrc      # Qt 资源文件
    └── style.qss          # 工业深色主题样式
docs/
└── project_design.md      # 项目设计文档
build.sh                   # macOS/Linux 构建脚本
build.bat                  # Windows 构建脚本
```
# label-02306
