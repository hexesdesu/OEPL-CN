# ESP32-C5 AP 移植说明

本仓库包含 ESP32-C5 的 BLE-only AP 移植，来源为对两块 Waveshare C5 开发板的实机验证。C5 使用 pioarduino 平台（Arduino 3.x / IDF 5.5.x）与 NimBLE-Arduino 2.5.0，不依赖 sub-GHz 射频。

## 支持的板卡与环境

| 环境名 | 板卡 | Flash / PSRAM | 屏幕 | 说明 |
|---|---|---|---|---|
| `BLE_ONLY_C5_N16R8` | Waveshare ESP32-C5-WIFI6-KIT-N16R8 | 16 MB / 8 MB | 无 | 纯 BLE AP，可接价签 |
| `BLE_ONLY_C5LCD_N32R8` | Waveshare ESP32-C5-LCD-2.73 | 32 MB / 8 MB | ILI9488 320×320 | 额外把板载 LCD 作为 AP 实时状态面板 |
| `BLE_ONLY_C5` | 通用 C5 基线 | — | 无 | 上两者的基础配置，一般直接用上面的具体环境 |
| `C5R8_32M` | 32 MB C5 短名构建 | 32 MB / 8 MB | 无 | 用于规避 Windows 长路径的构建别名 |

## 编译

```bash
# 无屏 C5（COM7 那块）
pio run -e BLE_ONLY_C5_N16R8

# 带 LCD 状态屏的 C5（COM6 那块）
pio run -e BLE_ONLY_C5LCD_N32R8
```

首次编译会注入 TFT_eSPI 的 ESP32-C5 端口与 PSRAM 补丁（`scripts/patch_tft_espi_c5.py`）；LCD 环境还会把 ILI9488 驱动的默认 320×480 改成这块 2.73 英寸屏的 320×320。

Windows 上若 Rust 工具报 `InvalidFilename`（长路径），把构建目录指到短路径，例如：

```bash
PLATFORMIO_BUILD_DIR=C:/pio/build_cn pio run -e BLE_ONLY_C5LCD_N32R8
```

## 烧录

ESP32-C5 的 bootloader 偏移是 **0x2000**（不是常见的 0x1000）。首次烧录或擦除后需要写全套镜像，并单独写文件系统：

```bash
esptool --chip esp32c5 --port COMx write-flash \
  0x2000 bootloader.bin \
  0x8000 partitions.bin \
  0xe000 boot_app0.bin \
  0x10000 firmware.bin \
  0x910000 littlefs.bin
```

`littlefs.bin` 由 `pio run -e <env> -t buildfs` 生成。擦除后忘记写文件系统会导致 LittleFS 挂载失败（-84）、配置与 tagDB 无法保存。

日常只更新 app 时，只刷 `0x10000 firmware.bin` 即可。

## LCD 状态面板（`BLE_ONLY_C5LCD_N32R8`）

屏幕不是作为 tag 加入管理，而是由独立任务直接读取 AP 内部状态（`apInfo` / `config` / tagDB / WiFi / NTP / 内存）绘制，无 tagDB/content 中转延迟。三页：

- **AP status**：别名、状态、运行模式、radio、信道、IP、RSSI、时间、uptime、堆/PSRAM
- **Tags**：标签数、待发块、MAC 列表
- **System**：环境、构建时间、Flash/PSRAM/LittleFS、TF 卡、背光

按键：PREV/NEXT 切页；ENTER 短按切背光 100%/40%，长按回首页。TF 卡只检测类型/容量，不写日志；图片资源放在内部 32 MB Flash。

注意：esptool 的 RTS 复位不一定能让板载 CH32V003 / LCD 完整复位。刷完 app 后若屏幕背光亮但无内容，**拔插一次 USB 重新上电**即可恢复，不是固件损坏。固件里已有开机 3 秒自动复位 + 全屏清黑作为兜底。

## BLE 价签下发

C5 移植使用 NimBLE。BLE 连接时 MAC 必须以正常顺序传给 `NimBLEAddress`（该构造函数内部会反转），否则会连到倒序地址并 30 秒超时，表现为价签一直显示 `noap`、下发无反应。此修复对**所有** C5 BLE 环境生效，包括无屏版本。

连接失败时串口会打印 `BLE onConnectFail reason=<n> peer=<mac>`，便于区分是地址、连接参数还是共存问题。

## 已知事项

- USB CDC 不用于日志：打开 `ARDUINO_USB_CDC_ON_BOOT` 会让 TFT_eSPI / TJpg_Decoder 里的 `Serial` 展开成未声明的 `USBSerial` 而编译失败。COM6 的 C5LCD 没有串口日志，是有意的取舍。
- SPI 屏幕速率设为 10 MHz：40 MHz 下 ILI9488 会出现文字发花。
- 启动日志中 `MSPI Timing: Failed to allocate dummy cacheline for PSRAM memory barrier!` 是已知无害日志。
- 5 GHz Wi-Fi 尚未实机验证。
