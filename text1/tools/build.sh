#!/usr/bin/env bash
# 编译固件：cmake 配置(如需要) + ninja 编译 + 显示大小
# 用法：./tools/build.sh [clean]
set -e
source "$(dirname "$0")/env.sh"

if [ "$1" = "clean" ]; then
    info "Cleaning build directory..."
    rm -rf "$BUILD_DIR"
fi

# 首次或 CMakeLists 变更时重新配置
if [ ! -f "$BUILD_DIR/build.ninja" ]; then
    info "Configuring CMake (first build)..."
    mkdir -p "$BUILD_DIR"
    "$CMAKE" -S "$PROJ_ROOT" -B "$BUILD_DIR" -G Ninja \
        -DCMAKE_MAKE_PROGRAM="$NINJA" \
        -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
        -DCMAKE_BUILD_TYPE=Debug
fi

info "Building firmware..."
"$NINJA" -C "$BUILD_DIR"

if [ -f "$HEX_FILE" ]; then
    ok "Firmware ready: $HEX_FILE"
else
    err "Build finished but hex not found"
    exit 1
fi
