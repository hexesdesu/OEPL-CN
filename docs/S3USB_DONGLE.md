# S3 USB Dongle N16R8（Pocket Dongle S3 0.96"）

一块 ESP32-S3 + 16MB Flash + 8MB 合封 PSRAM（N16R8）的 USB Dongle 形态开发板，
板载 0.96" ST7735S（80×160）屏，TF 卡座被改作射频模块接口。

本仓库只启用 **BLE_ONLY** 一种编译环境；外挂 C6 / H2 / TLSR825x 的环境已按引脚契约预留
（在 `platformio.ini` 中以注释形式保存），等对应载板实现并验证后再启用、发布固件。

## 编译环境

| env | 状态 | 说明 |
|---|---|---|
| `Dongle_S3_096_BLE_ONLY` | **启用** | 无射频，`BLE_ONLY` + `HAS_BLE_WRITER`；`AP_STATE_NORADIO` 下仍跑 `contentRunner()`，BLE 下发队列可用 |
| `Dongle_S3_096_C6` | 预留（注释） | 外挂 ESP32-C6，`C6_OTA_FLASHING` + `FLASHER_DEBUG_SHARED` 共享单 UART |
| H2 / TLSR825x | 预留（说明） | 同一张 TF 座，仅换射频宏；见 `radio-module-selection.zh-CN.md` §6 |

```bash
cd ESP32_AP-Flasher
python -m platformio run -e Dongle_S3_096_BLE_ONLY
python -m platformio run -e Dongle_S3_096_BLE_ONLY -t upload
python -m platformio run -e Dongle_S3_096_BLE_ONLY -t uploadfs   # WebUI 文件系统
```

## 接线（S3 侧，四种射频通用）

| 卡脚 | S3 GPIO | 用途（C6 为例） |
|---|---|---|
| TF-3 CMD | 18 | C6 U0RXD（S3 TX） |
| TF-2 DAT0 | 16 | C6 U0TXD（S3 RX） |
| TF-5 CLK | 17 | C6 EN（复位） |
| TF-1 CD | 47 | C6 GPIO9（BOOT） |
| TF-7 DAT1 | 15 | 备用 |
| TF-8 DAT2 | 48 | 备用 |
| TF-4 / TF-6 | 3V3 / GND | 供电 |

BLE_ONLY 环境这几根全部设为 `-1`，不驱动任何射频脚。

## 已知坑与补丁

- `ips_display.cpp` 默认把背光写死在 GPIO14，但本板 GPIO14 是 LCD 的 RST；GPIO8（YELLOW_SENSE）
  也被显示占用。已通过补丁让这两个宏可被 `platformio.ini` 覆盖， env 里设 `TFT_BACKLIGHT=-1`
  彻底关闭背光控制。补丁见 `patches/s3usb-dongle-backlight.patch`。
- `leds.cpp` 的两处 `ledcSet(1, config.tft)` 已加同样的 `TFT_BACKLIGHT >= 0` 保护，消除
  `LEDC is not initialized` 报错。
- 无硬件 UART 调试口：Serial 走 USB CDC（`ARDUINO_USB_MODE=1` + `ARDUINO_USB_CDC_ON_BOOT=1`），
  PlatformIO 串口监视器需 `monitor_dtr=0` / `monitor_rts=0`，否则一开监视器就复位。
- 即使不接任何射频模块，短接 TF-2（GPIO16）与 TF-3（GPIO18）也能让 `checkRadio()` 进入
  `AP_STATE_NORADIO`，效果等同于 `BLE_ONLY`——不需要为验证 BLE 而重刷固件。

## 详细文档

| 文档 | 内容 |
|---|---|
| `pocket-dongle-s3-096-c6.zh-CN.md` | 板级接线、焊盘、PSRAM、实测记录（含 BLE-only 下发成功 `updatecount=2`） |
| `radio-module-selection.zh-CN.md` | C6/H2/TLSR/A7105 四选一触点契约、2MB Flash 分析、模块外围电路、固件开源情况 |
| `porting-ap-to-new-board.zh-CN.md` | 通用 S3 N16R8 移植指南：宏清单、env 对照、排错 |

## 编译验证

在 3.01 基线（`ffe29875`）上实测：

```
python -m platformio run -e Dongle_S3_096_BLE_ONLY
# SUCCESS — 213.52s
# RAM:   26.1% (85,476 / 327,680 B)
# Flash: 40.4% (1,904,305 / 4,718,592 B app 分区)
```

产物：`ESP32_AP-Flasher/.pio/build/Dongle_S3_096_BLE_ONLY/firmware.bin`（1.9 MB）。

## 发布状态

当前**不发布**本板的预编译固件：BLE_ONLY 环境已验证可编译，但尚未纳入 release 与 OTA 列表。
外载板射频方案实现并实测后，再按 YELLOWAP 的发布流程补 `binaries.json` / release 资产。
