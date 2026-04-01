#!/bin/bash

# Modbus 协议解析器 - 自动构建脚本 (非交互式)
# 兼容 macOS 和 Linux
# 支持 Qt 5.x（推荐 5.13.2，其他版本也可）

set -e

echo "=========================================="
echo "  Modbus RTU 协议解析器 - 自动构建"
echo "=========================================="

# 检测操作系统
if [[ "$OSTYPE" == "darwin"* ]]; then
    OS_TYPE="macos"
    echo "检测到: macOS"
elif [[ "$OSTYPE" == "linux-gnu"* ]]; then
    OS_TYPE="linux"
    echo "检测到: Linux"
else
    echo "错误: 不支持的操作系统 $OSTYPE"
    exit 1
fi

# 查找 Qt（优先 5.13.2，其次其他 5.x 版本）
QMAKE_PATH=""
FOUND_VERSION=""

# macOS 搜索路径（按优先级排序：5.13.2 > 其他 5.x）
if [[ "$OS_TYPE" == "macos" ]]; then
    PREFERRED_PATHS=(
        "$HOME/Qt/5.13.2/clang_64/bin/qmake"
        "/usr/local/Qt-5.13.2/bin/qmake"
        "/opt/Qt/5.13.2/clang_64/bin/qmake"
    )
    FALLBACK_PATTERNS=(
        "$HOME/Qt/5.*/clang_64/bin/qmake"
        "/usr/local/Qt-5.*/bin/qmake"
        "/opt/Qt/5.*/clang_64/bin/qmake"
    )
fi

# Linux 搜索路径
if [[ "$OS_TYPE" == "linux" ]]; then
    PREFERRED_PATHS=(
        "$HOME/Qt/5.13.2/gcc_64/bin/qmake"
        "/opt/Qt/5.13.2/gcc_64/bin/qmake"
        "/usr/local/Qt-5.13.2/bin/qmake"
    )
    FALLBACK_PATTERNS=(
        "$HOME/Qt/5.*/gcc_64/bin/qmake"
        "/opt/Qt/5.*/gcc_64/bin/qmake"
        "/usr/local/Qt-5.*/bin/qmake"
    )
fi

# 优先查找 5.13.2
for path in "${PREFERRED_PATHS[@]}"; do
    if [[ -x "$path" ]]; then
        QMAKE_PATH="$path"
        FOUND_VERSION="5.13.2"
        break
    fi
done

# 如果没找到 5.13.2，查找其他 5.x 版本
if [[ -z "$QMAKE_PATH" ]]; then
    for pattern in "${FALLBACK_PATTERNS[@]}"; do
        for path in $pattern; do
            if [[ -x "$path" ]]; then
                QMAKE_PATH="$path"
                FOUND_VERSION=$("$path" -query QT_VERSION 2>/dev/null || echo "5.x")
                break 2
            fi
        done
    done
fi

# 尝试系统 qmake
if [[ -z "$QMAKE_PATH" ]] && command -v qmake &> /dev/null; then
    QT_VER=$(qmake -query QT_VERSION 2>/dev/null || echo "unknown")
    # 接受任何 5.x 版本
    if [[ "$QT_VER" == 5.* ]]; then
        QMAKE_PATH="qmake"
        FOUND_VERSION="$QT_VER"
    fi
fi

if [[ -z "$QMAKE_PATH" ]]; then
    echo ""
    echo "错误: 未找到 Qt 5.x"
    echo ""
    echo "请安装 Qt 5.x（推荐 5.13.2）到以下路径之一:"
    for path in "${PREFERRED_PATHS[@]}"; do
        echo "  - $(dirname $(dirname $path))"
    done
    echo ""
    echo "或使用 aqtinstall 安装:"
    echo "  pip install aqtinstall"
    if [[ "$OS_TYPE" == "macos" ]]; then
        echo "  aqt install-qt mac desktop 5.13.2 clang_64 -O ~/Qt"
    else
        echo "  aqt install-qt linux desktop 5.13.2 gcc_64 -O ~/Qt"
    fi
    exit 1
fi

echo "使用 qmake: $QMAKE_PATH"
QT_VERSION=$("$QMAKE_PATH" -query QT_VERSION)
echo "Qt 版本: $QT_VERSION"

# 版本提示
if [[ "$QT_VERSION" != "5.13.2" ]]; then
    echo ""
    echo "提示: 推荐使用 Qt 5.13.2，当前版本 $QT_VERSION 也可正常编译运行"
fi

# 编译
echo ""
echo "开始编译..."

cd backend
rm -rf build
mkdir -p build
cd build

"$QMAKE_PATH" ../modbus-parser.pro

if [[ "$OS_TYPE" == "macos" ]]; then
    make -j$(sysctl -n hw.ncpu)
else
    make -j$(nproc)
fi

echo ""
echo "=========================================="
echo "  编译完成!"
echo "=========================================="

if [[ "$OS_TYPE" == "macos" ]]; then
    echo "运行: QT_MAC_WANTS_LAYER=1 open backend/build/modbus-parser.app"
else
    echo "运行: ./backend/build/modbus-parser"
fi
