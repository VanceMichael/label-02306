@echo off
REM Modbus 协议解析器 - Windows 自动构建脚本 (非交互式)
REM 支持 Qt 5.x（推荐 5.13.2，其他版本也可）

setlocal enabledelayedexpansion

echo ==========================================
echo   Modbus RTU 协议解析器 - 自动构建
echo ==========================================

REM 查找 Qt（优先 5.13.2，其次其他 5.x 版本）
set QMAKE_PATH=
set FOUND_VERSION=

REM 优先查找 5.13.2
set PREFERRED_PATHS=C:\Qt\5.13.2\mingw73_64\bin\qmake.exe;C:\Qt\5.13.2\msvc2017_64\bin\qmake.exe;%USERPROFILE%\Qt\5.13.2\mingw73_64\bin\qmake.exe;%USERPROFILE%\Qt\5.13.2\msvc2017_64\bin\qmake.exe

for %%p in (%PREFERRED_PATHS%) do (
    if exist "%%p" (
        set QMAKE_PATH=%%p
        set FOUND_VERSION=5.13.2
        goto :found_qmake
    )
)

REM 查找其他 5.x 版本
for /d %%d in (C:\Qt\5.*) do (
    if exist "%%d\mingw73_64\bin\qmake.exe" (
        set QMAKE_PATH=%%d\mingw73_64\bin\qmake.exe
        goto :found_qmake
    )
    if exist "%%d\mingw81_64\bin\qmake.exe" (
        set QMAKE_PATH=%%d\mingw81_64\bin\qmake.exe
        goto :found_qmake
    )
    if exist "%%d\msvc2017_64\bin\qmake.exe" (
        set QMAKE_PATH=%%d\msvc2017_64\bin\qmake.exe
        goto :found_qmake
    )
    if exist "%%d\msvc2019_64\bin\qmake.exe" (
        set QMAKE_PATH=%%d\msvc2019_64\bin\qmake.exe
        goto :found_qmake
    )
)

REM 查找用户目录下的 Qt
for /d %%d in (%USERPROFILE%\Qt\5.*) do (
    if exist "%%d\mingw73_64\bin\qmake.exe" (
        set QMAKE_PATH=%%d\mingw73_64\bin\qmake.exe
        goto :found_qmake
    )
    if exist "%%d\mingw81_64\bin\qmake.exe" (
        set QMAKE_PATH=%%d\mingw81_64\bin\qmake.exe
        goto :found_qmake
    )
    if exist "%%d\msvc2017_64\bin\qmake.exe" (
        set QMAKE_PATH=%%d\msvc2017_64\bin\qmake.exe
        goto :found_qmake
    )
    if exist "%%d\msvc2019_64\bin\qmake.exe" (
        set QMAKE_PATH=%%d\msvc2019_64\bin\qmake.exe
        goto :found_qmake
    )
)

REM 尝试系统 PATH 中的 qmake
where qmake >nul 2>&1
if %errorlevel% equ 0 (
    for /f "tokens=*" %%i in ('qmake -query QT_VERSION') do set QT_VER=%%i
    REM 接受任何 5.x 版本
    echo !QT_VER! | findstr /b "5." >nul
    if !errorlevel! equ 0 (
        set QMAKE_PATH=qmake
        goto :found_qmake
    )
)

echo.
echo 错误: 未找到 Qt 5.x
echo.
echo 请安装 Qt 5.x（推荐 5.13.2）到以下路径之一:
echo   - C:\Qt\5.13.2\mingw73_64
echo   - C:\Qt\5.13.2\msvc2017_64
echo   - %USERPROFILE%\Qt\5.13.2
echo.
echo 或使用 aqtinstall 安装:
echo   pip install aqtinstall
echo   aqt install-qt windows desktop 5.13.2 win64_mingw73 -O C:\Qt
exit /b 1

:found_qmake
echo 使用 qmake: %QMAKE_PATH%

REM 获取并显示版本
for /f "tokens=*" %%i in ('"%QMAKE_PATH%" -query QT_VERSION') do set QT_VERSION=%%i
echo Qt 版本: %QT_VERSION%

REM 版本提示
if not "%QT_VERSION%"=="5.13.2" (
    echo.
    echo 提示: 推荐使用 Qt 5.13.2，当前版本 %QT_VERSION% 也可正常编译运行
)

REM 检查编译器
set MAKE_CMD=
where mingw32-make >nul 2>&1
if %errorlevel% equ 0 (
    set MAKE_CMD=mingw32-make
) else (
    where nmake >nul 2>&1
    if %errorlevel% equ 0 (
        set MAKE_CMD=nmake
    )
)

if "%MAKE_CMD%"=="" (
    echo 错误: 未找到编译器 (mingw32-make 或 nmake)
    exit /b 1
)

echo 使用编译器: %MAKE_CMD%

REM 编译
echo.
echo 开始编译...

cd backend
if exist build rmdir /s /q build
mkdir build
cd build

"%QMAKE_PATH%" ..\modbus-parser.pro
if %errorlevel% neq 0 (
    echo 错误: qmake 失败
    exit /b 1
)

%MAKE_CMD%
if %errorlevel% neq 0 (
    echo 错误: 编译失败
    exit /b 1
)

echo.
echo ==========================================
echo   编译完成!
echo ==========================================

REM 查找可执行文件
if exist release\modbus-parser.exe (
    echo 运行: backend\build\release\modbus-parser.exe
) else if exist debug\modbus-parser.exe (
    echo 运行: backend\build\debug\modbus-parser.exe
) else if exist modbus-parser.exe (
    echo 运行: backend\build\modbus-parser.exe
)

exit /b 0
