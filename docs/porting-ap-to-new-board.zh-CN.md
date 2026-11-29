# 把 AP 固件移植到一块新开发板（纯配置）

本文对应 `ESP32_AP-Flasher/` 目录。结论先放前面：**移植一块新板 = 在 `platformio.ini` 里加一个 `[env:xxx]`，把引脚写进去**，
不需要改业务代码。只有两个引脚是硬编码在 C++ 里的，见第 5 节。

---

## 1. 先搞清楚"AP"是什么

OpenEPaperLink 的 AP 不是一块单独的射频芯片，而是 **ESP32 + 一颗刷了 AP 固件的 ZBS243 电子价签**：

```
        ┌──────────────┐   UART 115200 8N1   ┌──────────────────────┐
        │   ESP32-S3   │ ──────────────────► │  ZBS243 价签          │
        │  (主板/APP)   │ ◄────────────────── │  (跑 AP 固件, 射频端) │
        │              │   RESET (低有效)     │                      │
        └──────────────┘ ──────────────────► └──────────────────────┘
```

所以"移植 AP"要做的只是三件事：

1. 让固件知道 **串口、复位脚** 接在哪（`FLASHER_AP_TXD/RXD/RESET`）；
2. 让它知道这块板子 **有没有 PSRAM / 多大 Flash / 是否要屏和灯**；
3. 编译烧录。

串口协议、射频调度、网页服务、内容生成全部与板子无关，一行都不用改。

---

## 2. 硬件最低要求

| 项目 | 要求 | 说明 |
|---|---|---|
| 主控 | ESP32-S3，**16MB Flash + 8MB PSRAM** | PSRAM 缺失会直接 halt（`main.cpp` 的 `psramInit()` 失败即 `while(1)`），但**没有"必须 8MB"的检查**：≤2MB 也能跑，只做"传图"时 960×640 实测可行，跑服务器端渲染才会降级或失败。见 `pocket-dongle-s3-096-c6.zh-CN.md` 第 4.1–4.2 节 |
| 备选 | 经典 ESP32 + PSRAM + SD 卡 | 参考现成的 `OpenEPaperLink_PoE_AP`、`OpenEPaperLink_ESP32-PoE-ISO_AP` env |
| 射频端 | 一颗 ZBS243 价签，已刷 AP 固件 | 用 `Tag_Flasher/` 或官方 web flasher 刷 |
| 连线 | TX、RX、RESET 三根（+ 可选电源控制脚） | 见下节 |
| 文件系统 | LittleFS，分区用 `large_spiffs_16MB.csv` | 网页界面在 `data/`，必须单独烧一次 |

> 注意：`FLASHER_AP_*` 这组宏名字里有 "FLASHER"，但它同时被 AP 运行态使用
> （`serialap.cpp` 里 `AP_SERIAL_PORT.begin(115200, SERIAL_8N1, FLASHER_AP_RXD, FLASHER_AP_TXD)`）。
> 别因为名字以为只是烧录用的。

---

## 3. 新增的模板 env（已验证可编译）

仓库里已经加好了一块"通用 ESP32-S3 N16R8 开发板"的配置，可以直接当模板改：

`ESP32_AP-Flasher/platformio.ini` → `[env:ESP32_S3_N16R8_Generic_AP]`

默认引脚分配：

| 功能 | 宏 | 默认 GPIO | 备注 |
|---|---|---|---|
| 串口 TX（ESP → 射频） | `FLASHER_AP_TXD` | 17 | 必须和射频模块 RX 对接 |
| 串口 RX（射频 → ESP） | `FLASHER_AP_RXD` | 18 | 交叉接线 |
| 射频复位 | `FLASHER_AP_RESET` | 47 | 低电平复位 |
| 射频软电源 | `FLASHER_AP_POWER` | `{-1}` | 无软电源控制 |
| 屏幕 SCLK / MOSI / CS / DC / RST | `TFT_SCLK` / `TFT_MOSI` / `TFT_CS` / `TFT_DC` / `TFT_RST` | 12 / 11 / 10 / 9 / 4 | ST7789 172×320 |
| 屏幕背光 | *(硬编码)* | 14 | 见第 5 节，**改不了要动代码** |
| RGB 状态灯 | `FLASHER_RGB_LED` | 48 | DevKitC 板载 WS2812 |
| 单色状态灯 | `FLASHER_LED` | `-1` | 没有就 -1 |
| SPI 烧录相关 | `FLASHER_AP_SS/CLK/MOSI/MISO/TEST` | 全 `-1` | 不打算用 ESP32 烧价签就全 -1 |

改完就三行命令：

```bash
cd ESP32_AP-Flasher
pio run -e ESP32_S3_N16R8_Generic_AP              # 编译
pio run -e ESP32_S3_N16R8_Generic_AP -t upload    # 烧固件
pio run -e ESP32_S3_N16R8_Generic_AP -t uploadfs  # 烧文件系统（必须，否则网页打不开）
```

本机实测结果（espressif32 6.12.0 / Arduino 2.x）：

```
RAM:   16.7% (used 54860 bytes from 327680 bytes)
Flash: 27.7% (used 1307821 bytes from 4718592 bytes)
SUCCESS in 00:01:32
```

---

## 4. 宏清单：哪些必须、哪些可选

### 4.1 必需

| 宏 | 作用 |
|---|---|
| `FLASHER_AP_TXD` / `FLASHER_AP_RXD` | 与射频模块的串口，115200 8N1 |
| `FLASHER_AP_RESET` | 射频复位脚 |
| `FLASHER_AP_POWER` | 软电源脚数组，没有就 `{-1}` |
| `POWER_NO_SOFT_POWER` | 明确告诉固件"没有软电源"，否则烧录流程会去操作不存在的引脚 |
| `BOARD_HAS_PSRAM` | 没有这个宏不会启用 PSRAM；启用后若初始化失败会停机上锁 |
| `CONFIG_SPIRAM_USE_MALLOC=1` | 允许 malloc 落到 PSRAM |
| `CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC=y` | TLS 缓冲走 PSRAM（访问 GitHub/HTTPS 内容必需） |
| `board_build.arduino.memory_type` / `psram_type` | N16R8 = `qio_opi` / `qspi_opi`；配错会启动即崩 |
| `board_build.partitions` | 16MB 板用 `large_spiffs_16MB.csv`（app 4.5MB ×2 + 6.9MB LittleFS） |

### 4.2 可选功能

| 宏 | 作用 | 不定义时 |
|---|---|---|
| `HAS_TFT` + `ST7789_DRIVER`/`ST7735_DRIVER` + `TFT_WIDTH/HEIGHT/MOSI/SCLK/CS/DC/RST/RGB_ORDER` | 板载 IPS 屏，显示状态与日志 | 无屏 |
| `HAS_RGB_LED` + `FLASHER_RGB_LED` | WS2812 状态灯（颜色 = AP 状态） | 无 |
| `FLASHER_LED` | 单色 PWM 状态灯 | 填 `-1` |
| `HAS_BLE_WRITER` | 手机 BLE 直写价签 | 无 BLE 功能 |
| `HAS_SDCARD` + `SD_CARD_*` | 数据存 SD 卡（小 Flash 板子必需） | 存 LittleFS |
| `HAS_ETHERNET` + `ETHERNET_*` | 有线网（PoE 板） | 只用 WiFi |
| `HAS_SUBGHZ` | 支持 Sub-GHz 模块 | 只跑 2.4G 802.15.4 |
| `HAS_EXT_FLASHER` + `FLASHER_EXT_*` | 第二路烧录口 | 无 |
| `C6_OTA_FLASHING` / `HAS_H2` / `HAS_TSLR` / `HAS_ELECROW_C6` | 射频端是 ESP32-C6 / H2 / TLSR（而不是 ZBS243 价签） | 见下方第 4.3 节 |

### 4.3 一个隐藏的编译约束

`src/espflasher.cpp` 只有在定义了 `HAS_H2` / `HAS_ELECROW_C6` / `C6_OTA_FLASHING` / `HAS_TSLR`
之一时才能编译（它要用 `OTA_FW_JSON` 宏拼文件名）。

如果你和本模板一样，射频端是 ZBS243 价签（不经过 ESP32 二次烧录），**必须把 `espflasher.cpp` 排除出编译**，
否则会报 `expected ',' or ';' before 'OTA_FW_JSON'`：

```ini
build_src_filter =
	+<*>-<usbflasher.cpp>-<swd.cpp>-<webflasher.cpp>-<espflasher.cpp>
```

---

## 5. 曾经硬编码、现在可配置的两个引脚

这两处原来写死在 `src/ips_display.cpp` 里，已改成 `#ifndef` 包裹，可以从 `platformio.ini` 覆盖（不定义时行为与上游完全一致）：

| 宏 | 默认值 | 说明 |
|---|---|---|
| `TFT_BACKLIGHT` | 14（`HAS_ELECROW_ADV_2_8` 时为 38） | 屏幕背光 PWM 脚。**填 `-1` 表示背光不受 GPIO 控制**（背光直接接 3V3/GND 的板子必须这么写） |
| `YELLOW_SENSE` | 8（`HAS_GT911_TOUCH` 相关另有 45/19） | 上电读该脚判断"黄板"硬件，决定屏幕旋转方向 |

注意 `YELLOW_SENSE` 不是可有可无的：如果你板子上 GPIO8 接了别的东西并且上电为高电平，屏幕会被判成黄板而旋转 180°。

---

## 6. ESP32-S3 引脚禁区

给新板子排引脚时，以下 GPIO 不要占用：

| GPIO | 原因 |
|---|---|
| 0, 3, 45, 46 | 启动 strapping，上电电平会影响启动模式 |
| 19, 20 | 原生 USB D-/D+（用 USB 烧录/看日志时） |
| 33–37 | **N16R8 的 8MB Octal PSRAM 内部占用**，外接必崩 |
| 8, 14 | 第 5 节的背光 / 硬件识别脚，要么避开，要么用宏改掉 |
| 26–32 | 一般接 SPI Flash，勿动 |

---

## 7. 上电后怎么判断移植成功

串口 115200 应该打印出：

```
>
| AP Info - <型号>    |
| Ch   |             0x0F |
| Power|               0x0D |
| MAC  | ...              |
| Ver  |           0x.... |
| Link | legacy / v2        |
```

- `Link` 有值 → 串口 + 复位脚接对了，射频端在跑
- 一直 `no radio` / `AP_STATE_NORADIO` → 看第 8 节
- 网页：连上 AP 的 WiFi 或同一局域网访问 `http://<ip>/`，能打开说明 `uploadfs` 也烧对了

---

## 8. 常见问题

**一直找不到 radio**

1. TX/RX 接反了（`FLASHER_AP_TXD` 要接射频模块的 RX）—— 最常见的错误；
2. 复位极性：`APTagReset()` 是拉低 50ms 再拉高，如果你的模块是高电平复位，需要加反相；
3. 电平：ZBS243 是 3.3V，别用 5V；
4. 射频端没刷 AP 固件，或刷的是旧版本。

**屏幕白屏/花屏/上下颠倒**

- 白屏先查背光（GPIO14 是否接到 BL，`config.tft` 亮度是否为 0）；
- 花屏查 `TFT_RGB_ORDER`（`TFT_BGR` ↔ `TFT_RGB`）；
- 颜色反相加 `-D TFT_INVERSION_ON`；
- 方向不对是 `YELLOW_SENSE`（GPIO8）读到了高电平，导致 rotation 从 3 变 1。

**启动就重启 / 报 PSRAM 找不到**

- `board_build.arduino.memory_type` / `psram_type` 与实物不符。N16R8 是 `qio_opi` / `qspi_opi`；
  N8R2 是 `qio_qspi`；
- 用了 GPIO33–37 做外设，和 Octal PSRAM 打架。

**网页 404 / 只有空白页**

- 忘了 `-t uploadfs`。`data/` 里的网页不在固件里，是独立的一个分区。

**换了板子后编译报一堆错**

官方 README 的建议：换 env 之前先 `pio run -t clean`，不同板子的构建缓存会互相污染。

---

## 9. 参考：现成的 env 一览

| env | 板子 | 屏幕 | 烧录价签 | 备注 |
|---|---|---|---|---|
| `OpenEPaperLink_AP_and_Flasher` | ESP32-S3 DevKitC 16/8 | 无 | ✅ 双路 | 最全功能 |
| `ESP32_S3_16_8_YELLOW_AP` | 官方黄板 | ST7789 172×320 | ❌ | **最适合抄的参考** |
| `BLE_ONLY_AP` | ESP32-S3 16/8 | 无 | ❌ | 最小配置，纯 BLE 写标签 |
| `OpenEPaperLink_PoE_AP` | 经典 ESP32 PoE | 无 | ❌ | 走 SD 卡 |
| `OpenEPaperLink_ESP32-PoE-ISO_AP` | Olimex ESP32-PoE-ISO | 无 | ✅ | 有线网 + SD 卡 |
| `OpenEPaperLink_Mini_AP_v4` | ESP32-S3 16/8 | ST7735 **80×160** | ❌（外挂 flasher） | **80×160 屏的最佳参考**，布局已适配 |
| `ESP32_S3_N16R8_Generic_AP` | 通用 N16R8 | ST7789 | ❌ | **本次新增的移植模板** |
| `Dongle_S3_096_C6` | Pocket Dongle S3 0.96"（16MB Flash + 合封 PSRAM） | ST7735 80×160 | ❌（TF 槽改接 C6） | 见 `pocket-dongle-s3-096-c6.zh-CN.md` |
