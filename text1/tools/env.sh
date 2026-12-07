#!/usr/bin/env bash
# 公共环境配置：路径 + 颜色。被其它脚本 source。
# 所有路径用正斜杠，兼容 Git Bash / MSYS2。

PROJ_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$PROJ_ROOT/build-cmake"
HEX_FILE="$BUILD_DIR/text1.hex"

# 工具路径（按你的机器实际安装位置）
CMAKE="/c/Program Files/CMake/bin/cmake.exe"
NINJA="/c/Users/shujiCiallo/AppData/Local/Microsoft/WinGet/Packages/Ninja-build.Ninja_Microsoft.Winget.Source_8wekyb3d8bbwe/ninja.exe"
TOOLCHAIN="$PROJ_ROOT/cmake/gcc-arm-none-eabi.cmake"

OPENOCD="/c/OpenOCD-20240916-0.12.0/bin/openocd.exe"
OOC_SCRIPTS="/c/OpenOCD-20240916-0.12.0/share/openocd/scripts"
# stlink.cfg 是新版通用配置（stlink-v2.cfg 已 deprecated）
OOC_CFG=(-f "$OOC_SCRIPTS/interface/stlink.cfg" -f "$OOC_SCRIPTS/target/stm32f1x.cfg")

PYOCD="/d/python/Scripts/pyocd.exe"
SERIAL_PORT="${SERIAL_PORT:-COM3}"      # 可用环境变量覆盖，或 ./monitor.sh COM5
BAUD=115200

# 颜色
R='\033[0;31m'; G='\033[0;32m'; Y='\033[1;33m'; B='\033[0;34m'; N='\033[0m'

ok()   { echo -e "${G}[OK]${N} $*"; }
info() { echo -e "${B}[..]${N} $*"; }
warn() { echo -e "${Y}[!]${N} $*"; }
err()  { echo -e "${R}[ERR]${N} $*"; }
