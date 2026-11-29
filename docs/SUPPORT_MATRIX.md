# 支持矩阵

## AP

| AP | 编译环境 | 状态 | 备注 |
|---|---|---|---|
| ESP32-S2 Mini + ZBS243 | `S2_CN` | 支持 | 默认发行版；3.00 WebUI；无 OTA；4MB flash |
| YellowAP（S3 + C6 radio） | `ESP32_S3_16_8_YELLOW_AP` | 支持 | 环境已恢复并编译通过；发布固件为上游 3.01，见 `docs/YELLOWAP.md` |
| ESP32-S3 + C6 Nano AP | `ESP32_S3_C6_NANO_AP` | 支持 | 环境已恢复并编译通过；发布固件为上游 3.01，见 `docs/YELLOWAP.md` |
| ESP32-C6 Mini AP | 上游 env | 预留 | 默认不编译，配置见 `platformio.upstream.ini` |
| ESP32-H2 Mini AP | 上游 env | 预留 | 默认不编译，配置见 `platformio.upstream.ini` |
| S3 USB Dongle N16R8（BLE_ONLY） | `Dongle_S3_096_BLE_ONLY` | 支持（源码） | 无射频、纯 BLE 下发；可本地编译，暂不发布固件，见 `docs/S3USB_DONGLE.md` |
| S3 USB Dongle N16R8（C6/H2/TLSR 外挂） | `Dongle_S3_096_C6` 预留 | 预留 | 引脚契约已写入 ini 注释，等载板实现并验证后启用 |
| S3 / T-Panel / 4 寸屏 AP | 上游 env | 未纳入 | 与本发行版定位无关 |

## 价签

| 价签 | 状态 | 说明 |
|---|---|---|
| ZBS243 | 支持 | AP 端使用 `AP_FW_Pack.bin`；自动刷机修复已合入 |
| ZBS243 + NFC | 支持 | 价签带 NTAG I²C；AP 需开启 `CONTENT_NFCLUT` |
| TLSR8359 | 暂缓 | 用户要求先放放；后续可从价签固件侧继续 |
| CC1310 / CC2630 / Chroma / SOL_M2 等 | 未纳入 | 相关二进制已从本仓库移除 |

## 内容卡

| 内容卡 | 状态 | 宏 |
|---|---|---|
| QR 码 | 开启 | `CONTENT_QR` |
| RSS 订阅 | 开启 | `CONTENT_RSS` |
| NFC URL | 开启 | `CONTENT_NFCLUT` |
| 时间戳 | 开启 | `CONTENT_TIMESTAMP` |
| 时间原始数据 | 开启 | `CONTENT_TIME_RAWDATA` |
| Google 日历 | 关闭 | `CONTENT_CAL` |
| 周视图日历 | 关闭 | `CONTENT_BIGCAL` |
| Nordpool 电价 | 关闭 | `CONTENT_DAYAHEAD` |
| Buienradar 降雨雷达 | 关闭 | `CONTENT_BUIENRADAR` |

## NFC 说明

ZBS243 价签上的 NFC 是 NTAG I²C 芯片，手机“碰一碰”读取的是 NDEF URL。它不是传统二维码扫描，也不依赖 AP 的 2.4GHz 链路。

要让 NFC URL 生效，需要同时满足：

1. 价签固件写入了 NDEF URL。
2. AP 固件开启 `CONTENT_NFCLUT`。
3. 价签类型上报 `CAPABILITY_HAS_NFC=0x40`。
4. 如需 NFC 唤醒，还需 `CAPABILITY_NFC_WAKE=0x80`。

本仓库的 `S2_CN` 已经开启 `CONTENT_NFCLUT`。

## tagtype 定义

| 分组 | 状态 | 说明 |
|---|---|---|
| Solum M2 / 早期 Solum | 保留 | `00 01 02 03 04 05 11 12 22 26` |
| Solum M3 / nRF 兼容型号 | 保留 | `28`–`4F`、`53`、`90`–`93` 中的 M3 定义 |
| Hanshow（含 TLSR 型） | 保留 | `54`–`71` 中的 HS/TLSR 定义 |
| ConfigMode / 段码屏 | 保留 | `F0`、`FA` |
| Chroma / Gicisky / GFSK / TFT / 示例 | 移除 | 共删除 40 项 |

完整清单和原因见 [TAG_TYPES.md](TAG_TYPES.md)。tagtype 与 AP release 的默认 repo 均为 `hexesdesu/OEPL-CN`；价签固件 OTA 仍显式指向上游，详见 [YELLOWAP.md](YELLOWAP.md)。

