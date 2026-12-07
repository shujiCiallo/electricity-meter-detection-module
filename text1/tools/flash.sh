#!/usr/bin/env bash
# 通过 ST-Link V2 烧录固件（OpenOCD）
# 用法：./tools/flash.sh          # 先编译再烧录
#       ./tools/flash.sh --no-build   # 只烧录现有 hex
set -e
source "$(dirname "$0")/env.sh"

if [ "$1" != "--no-build" ]; then
    "$(dirname "$0")/build.sh"
fi

if [ ! -f "$HEX_FILE" ]; then
    err "Hex not found: $HEX_FILE"
    exit 1
fi

info "Flashing via ST-Link V2 (OpenOCD)..."
info "Waiting for debug probe ... connect ST-Link and press any key is not needed; ensure it is plugged in."

"$OPENOCD" "${OOC_CFG[@]}" \
    -c "program \"$(cygpath -m "$HEX_FILE" 2>/dev/null || echo "$HEX_FILE")\" verify reset exit"

ok "Flash done."
