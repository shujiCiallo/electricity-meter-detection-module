# 脱离 IDE 的命令行开发工作流（WezTerm + Neovim）

本工程现在有**两套并存的构建体系**，源码完全共用：
- `MDK-ARM/`：原 Keil AC5 工程（保留作备份/对比）
- `CMakeLists.txt` + `build-cmake/`：新的 GCC 命令行构建（日常使用）

## 目录结构

```
text1/
├── Core/                       # CubeMX 生成层（寄存器初始化、中断入口、main 骨架）
│   ├── Inc/  Src/
├── app/                        # 应用层：smart_meter.c/.h（页面逻辑、按键事件、LED 反馈）
├── hardware/                   # 硬件驱动层（OO 风格，引脚一律用 Core/Inc/main.h 的宏）
│   ├── Button/                 # 通用按键对象 + 1ms 状态机消抖
│   ├── LED/                    # 通用 LED 对象（On/Off/Toggle/Get）
│   ├── OLED/                   # OLED 驱动（硬件 I2C2：PB10=SCL/PB11=SDA，地址0x78）+ 字模数据（GBK）
│   └── Serial/                 # printf 重定向（AC5 fputc / GCC __io_putchar 双支持）
├── CMakeLists.txt              # 用户维护：源文件、GBK 编码、hex 生成、烧录 target
├── cmake/
│   ├── gcc-arm-none-eabi.cmake # CubeMX 生成的 GCC toolchain（ST 官方）
│   ├── stm32cubemx/            # CubeMX 生成的 HAL 源文件清单（勿改，regen 会覆盖）
│   └── ...
├── STM32F103XX_FLASH.ld        # 链接脚本（256K Flash / 48K RAM）
├── build-cmake/
│   ├── text1.elf / .hex / .bin # 构建产物
│   ├── text1.map               # 链接 map
│   └── compile_commands.json   # 供 nvim LSP (clangd) 使用
└── tools/
    ├── env.sh                  # 公共路径/颜色（被其它脚本 source）
    ├── build.sh                # 编译
    ├── flash.sh                # 烧录（ST-Link V2 + OpenOCD）
    ├── erase.sh                # 擦除 Flash
    └── monitor.sh              # 串口监视 115200
```

## 日常命令（在项目根 `text1/` 下）

```bash
./tools/build.sh              # 编译（首次自动 cmake 配置，之后增量编译）
./tools/build.sh clean        # 完全清理后重新编译
./tools/flash.sh              # 编译 + 烧录（一条龙）
./tools/flash.sh --no-build   # 只烧录现有 hex
./tools/monitor.sh            # 串口监视，默认 COM3
./tools/monitor.sh COM5       # 指定串口
./tools/erase.sh              # 擦除 Flash
```

也可直接用 CMake target：
```bash
cmake --build build-cmake
cmake --build build-cmake --target flash
cmake --build build-cmake --target monitor
```

## WezTerm 分屏建议

在 `wezterm.lua` 里加一个按键，横向分出三块：nvim 编辑 / 编译烧录 / 串口监视。
例如（示意）：

```lua
local wezterm = require 'wezterm'
local config = wezterm.config_builder()
config.keys = {
  { key = 'd', mods = 'LEADER', action = wezterm.action.SplitHorizontal { domain = 'CurrentPaneDomain' } },
}
return config
```

分屏后分别运行 `nvim .`、`./tools/build.sh && ./tools/flash.sh`、`./tools/monitor.sh`。

## Neovim 中的快捷键（可选）

因为你要的是脚本，这里只给出映射示例，写进 `init.lua` 即可：

```lua
vim.keymap.set('n', '<F7>', function() vim.cmd('!./tools/build.sh') end, { desc = 'Build firmware' })
vim.keymap.set('n', '<F8>', function() vim.cmd('!./tools/flash.sh') end, { desc = 'Flash firmware' })
vim.keymap.set('n', '<F9>', function() vim.cmd('!wezterm cli split-pane -- ./tools/monitor.sh') end, { desc = 'Serial monitor' })
```

## 关键注意事项（血泪教训）

1. **GBK 编码不能破**：所有含中文的 `.c/.h` 必须是 GBK。GCC 靠 CMakeLists 里的
   `-finput-charset=GBK -fexec-charset=GBK` 正确把中文字节写进固件。
   用 nvim 编辑时，确保 `:set fileencoding=gbk`（或在 init.lua 里按文件类型设）。
   如果某文件被存成 UTF-8，编译会报 `failure to convert GBK to UTF-8`。
2. **不要用 CubeMX 重新生成整个工程**：会覆盖你 app/hardware 里的字模和业务代码。
   如果必须改外设配置，只从 CubeMX 复制 `Core/` 和 `cmake/stm32cubemx/` 的相关文件。
3. **printf 重定向两套并存**：`serial.c` 里 `fputc`（Keil AC5）和 `__io_putchar`（GCC newlib）
   用条件编译隔离，互不干扰。GCC 侧靠 `syscalls.c` 的 weak `_write` 调用 `__io_putchar`。
4. **Flash target 需要接 ST-Link V2**：没接时 OpenOCD 会报 `Error: open failed`，属正常。
5. **串口号**：默认 COM3，用环境变量 `SERIAL_PORT=COM7` 或参数 `./tools/monitor.sh COM7` 覆盖。
