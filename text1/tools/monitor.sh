#!/usr/bin/env bash
# 串口监视器（115200 8N1）
# 用法：./tools/monitor.sh          # 用默认 COM3
#       ./tools/monitor.sh COM5     # 指定端口
#       SERIAL_PORT=COM7 ./tools/monitor.sh
set -e
source "$(dirname "$0")/env.sh"

PORT="${1:-$SERIAL_PORT}"

if [ -f "$PYOCD" ]; then
    info "Serial monitor on $PORT @ $BAUD (Ctrl+C to exit)"
    "$PYOCD" serial --port "$PORT" --baudrate "$BAUD"
else
    warn "pyocd not found at $PYOCD"
    warn "Use any serial terminal (PuTTY/MobaXterm/wezterm) at $BAUD 8N1 on $PORT"
    exit 1
fi
