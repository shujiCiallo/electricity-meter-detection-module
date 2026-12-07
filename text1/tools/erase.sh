#!/usr/bin/env bash
# 擦除 STM32 Flash（OpenOCD + ST-Link V2）
set -e
source "$(dirname "$0")/env.sh"

warn "This will ERASE the entire flash of STM32F103RC."
info "Erasing via ST-Link V2..."
"$OPENOCD" "${OOC_CFG[@]}" \
    -c "init" -c "halt" -c "flash erase_sector 0 0 last" -c "reset" -c "exit"
ok "Erase done."
