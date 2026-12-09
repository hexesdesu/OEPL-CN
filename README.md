# OEPL-CN

基于 [OpenEPaperLink](https://github.com/OpenEPaperLink/OpenEPaperLink) 的国内精简发行版。

这个仓库只做一件事：把 OEPL 上游项目裁剪成**少数常用 AP + 国内常见价签**的可维护发行版，避免普通用户面对上游仓库里大量无关硬件和实验项目。

> 注意：本仓库不是用来给上游提 PR 的地方。  
> 上游 PR 和同步仍使用 `hexesdesu/OpenEPaperLink` fork，详见 [UPSTREAM.md](UPSTREAM.md)。

---

## 当前支持范围

| 类别 | 型号 / 配置 | 状态 | 说明 |
|---|---|---|---|
| AP | ESP32-S2 Mini + ZBS243 射频（`S2_CN`） | 支持，默认 | 3.00 WebUI、无 OTA、4MB flash |
| AP | YellowAP（ESP32-S3 + ESP32-C6） | 支持 | S3 编译环境已恢复；上游 3.01 固件与 C6 radio 均可从本仓库 OTA |
| AP | ESP32-S3 + C6 Nano AP | 支持 | `ESP32_S3_C6_NANO_AP` 编译环境已恢复，3.01 固件一并同步 |
| AP | S3 USB Dongle N16R8（BLE_ONLY） | 支持（源码） | 纯 BLE 下发，可本地编译；暂不发布固件，见 `docs/S3USB_DONGLE.md` |
| AP | ESP32-C5（BLE_ONLY，无屏） | 支持（源码） | `BLE_ONLY_C5_N16R8`，纯 BLE，见 `docs/ESP32-C5.md` |
| AP | ESP32-C5-LCD-2.73（带状态屏） | 支持（源码） | `BLE_ONLY_C5LCD_N32R8`，板载 LCD 直读 AP 状态，见 `docs/ESP32-C5.md` |
| AP | S3 USB Dongle 外挂 C6 / H2 / TLSR | 预留 | 引脚契约已写入 ini 注释，等载板实现并验证后启用 |
| AP | C6 / H2 Mini AP | 预留 | 默认不编译，配置可从 `docs/platformio.upstream.ini` 恢复 |
| 价签 | ZBS243 | 支持 | AP 端 `AP_FW_Pack.bin` 已内置，自动刷机修复已合入 |
| 价签 | TLSR8359 | 暂未纳入 | 待验证，见 `docs/SUPPORT_MATRIX.md` |
| 内容卡 | QR / RSS / NFC URL / 时间戳 / 时间原始数据 | 开启 | 适合国内使用 |
| 内容卡 | Google 日历 / 电价 / Buienradar | 关闭 | 国内不可用或无意义 |
| NFC | NTAG I²C NDEF URL | 支持 | 手机“碰一碰”读 URL，不是传统扫码 |
| tagtype 定义 | Solum / M3 / Hanshow（含 TLSR）+ ConfigMode | 支持 | 共 74 项，原始 hwType 不变，从 OEPL-CN/main 拉取 |

---

## 仓库结构

```text
OEPL-CN/
├─ ESP32_AP-Flasher/     # AP 源码与 S2_CN 编译环境
├─ ARM_Tag_FW/           # 保留的价签/AP 辅助固件源码
├─ Tag_Flasher/          # 价签烧录工具
├─ binaries/ZBS-AP/      # ZBS243 AP 固件
├─ binaries/YellowAP/    # 上游 3.01 YellowAP S3/S3+C6 Nano 固件
├─ binaries/ESP32-C6/    # C6 radio 固件与 manifest
├─ firmware/             # 已编译好的发布固件与 release 元数据 JSON
├─ patches/              # 可回传上游的补丁
├─ docs/                 # 中文文档与完整上游配置备份（含 ESP32-C5.md）
├─ scripts/              # 同步、构建与 release 元数据脚本
└─ UPSTREAM.md           # 上游基线与同步策略

ESP32-C5 相关源码在 `ESP32_AP-Flasher/` 内：板定义 `boards/esp32-c5-*.json`、
状态面板 `src/status_display.cpp`、TFT_eSPI 端口补丁 `scripts/tft_espi_c5/` 与
`scripts/patch_tft_espi_c5.py`、C5 模拟器 `emulator/`。详见 `docs/ESP32-C5.md`。
```

详细保留/删除清单见 [docs/STRUCTURE.md](docs/STRUCTURE.md)。

---

## 使用现成固件

发布固件位于 `firmware/`：

| 文件 | 用途 |
|---|---|
| `S2_CN_FULL_4MB.bin` | 整片 4MB flash 镜像，从 `0x0` 写入 |
| `S2_CN_NanoAP_3.00_NFC_firmware.bin` | 仅 app 分区 |
| `S2_CN_webui_fs.bin` | 仅 WebUI 文件系统分区 |
| `bootloader.bin` / `partitions.bin` | 单独烧录时使用 |
| `README_烧录说明.txt` | 详细烧录步骤与偏移 |
| `binaries.json` / `filesystem.json` / `files.json` | GitHub Release 元数据，与固件同目录 |

刷机前请先阅读 `firmware/README_烧录说明.txt`。

YellowAP / S3+C6 Nano AP 使用本仓库的 GitHub Release：

- Release：`cn-3.01-yellow-r1`
- S3 app：`binaries/YellowAP/ESP32_S3_16_8_YELLOW_AP.bin`
- S3+C6 Nano app：`binaries/YellowAP/ESP32_S3_C6_NANO_AP.bin`
- C6 radio 固件：`binaries/ESP32-C6/`（WebUI 自动生成更新地址）
- 说明：[docs/YELLOWAP.md](docs/YELLOWAP.md)

---

## 自行编译

在 Git Bash 或 Linux/macOS 环境中：

```bash
bash scripts/build_s2_cn.sh
```

脚本会编译：

1. `S2_CN` app 固件
2. `S2_CN` WebUI 文件系统

输出仍在 `ESP32_AP-Flasher/.pio/build/S2_CN/` 下，脚本会打印路径，不会自动覆盖 `firmware/` 里的发布文件。

ESP32-C5 环境直接用 PlatformIO 编译（不发布现成固件）：

```bash
cd ESP32_AP-Flasher
pio run -e BLE_ONLY_C5_N16R8        # 无屏 C5
pio run -e BLE_ONLY_C5LCD_N32R8     # 带 LCD 状态屏的 C5
```

板卡引脚、烧录偏移（bootloader 在 `0x2000`）、LittleFS、LCD 面板与 BLE 价签说明见 [docs/ESP32-C5.md](docs/ESP32-C5.md)。

---

## 与上游的关系

- 上游项目：<https://github.com/OpenEPaperLink/OpenEPaperLink>
- 用于 PR 的 fork：<https://github.com/hexesdesu/OpenEPaperLink>
- 本仓库源码基线：`ffe29875`
- YellowAP / S3+C6 Nano 固件基线：上游 release `3.01`，未使用未发布的 master 构建
- 本仓库导入了以下 fork 提交的结果：
  - `a15dc6cd`：修复 ZBS243 AP 自动刷机 `failed to connect`
  - `f8ce16d6`：添加 S2_CN 编译环境

本仓库不会修改 OEPL 协议、公共头文件和 tag type 定义，只做目录裁剪、编译配置、中文文档和发布管理。

---

## 已知限制

- 无 OTA：S2_CN 使用单 app 分区，升级需要重新烧录。
- ESP32-C5 环境只提供源码，不发布现成固件；5 GHz Wi-Fi 尚未实机验证。C5LCD 刷机后若屏幕无内容，拔插一次 USB 重新上电，详见 `docs/ESP32-C5.md`。
- TLSR8359 暂未纳入支持矩阵。
- C6/H2 AP 仍只保留备份配置；YellowAP / S3+C6 Nano 的 S3 环境已恢复并验证可编译，但发布固件仍使用上游 3.01 预编译版本。
- 价签 OTA（`binaries/Tag`）仍在 WebUI 中显式指向上游，避免本仓库的精简清单导致 404。
- 上游更新后需要手动同步白名单文件，不能盲目整仓合并。

---

## 许可

遵循上游 OpenEPaperLink 的开源许可，见 [LICENSE](LICENSE)。
