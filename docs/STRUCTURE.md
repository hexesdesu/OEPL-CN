# 目录保留与删除说明

本仓库从上游 fork 的干净工作区导出，体积约 14MB。上游完整工作区约 300MB，主要来自 `.git` 历史和本地构建产物。

## 保留

| 路径 | 原因 |
|---|---|
| `ESP32_AP-Flasher/` | AP 源码、S2_CN 编译环境、WebUI 资源 |
| `ARM_Tag_FW/OpenEPaperLink_esp32_C6_AP/` | 备用 C6 相关源码 |
| `ARM_Tag_FW/OpenEPaperLink_esp32_H2_AP/` | 备用 H2 相关源码 |
| `ARM_Tag_FW/Arduino_OpenEPaperLink_C6_AP/` | 备用 C6 Arduino 源码 |
| `ARM_Tag_FW/Arduino_OpenEPaperLink_H2_AP/` | 备用 H2 Arduino 源码 |
| `Tag_Flasher/` | 价签烧录工具 |
| `binaries/ZBS-AP/` | ZBS243 AP 固件 |
| `binaries/YellowAP/` | 上游 3.01 YellowAP / S3+C6 Nano 固件 |
| `binaries/ESP32-C6/` | C6 radio 固件与 manifest，供 WebUI 更新使用 |
| `firmware/` | 已编译的发布固件，以及 `binaries.json` / `filesystem.json` / `files.json` release 元数据 |
| `patches/` | 可回传上游的补丁（含 `s3usb-dongle-backlight.patch`：让背光/检测脚可覆盖） |
| `resources/` | WebUI/字体等构建资源 |
| `oepl-*.h`、`tag_types.h` | OEPL 协议与价签定义，必须保留 |
| `genfilelist.py` | 构建辅助脚本 |
| `LICENSE` | 上游许可 |

## 删除

| 路径 | 原因 |
|---|---|
| `.git/`（fork 原历史） | 新发行仓从单个基线提交开始 |
| `.git/` 内的 `.pio/` | 本地构建产物，不应入库 |
| `Hardware/` | 不做 PCB 派生 |
| `miscellaneous/` | 实验工具与无关项目 |
| `.github/` | 上游多目标 CI，不适用于本发行版 |
| `binaries/Tag/` | 大量非 ZBS243 价签固件 |
| `binaries/TLSR/` | TLSR8359 暂缓 |
| `binaries/Other/` | 无关固件 |
| `binaries/ESP32-H2/` | 默认不发布 |
| `ARM_Tag_FW/OpenEPaperLink_TLSR/` | TLSR8359 暂缓，且体积较大 |
| `ARM_Tag_FW/ESP32_S3_to_C6_Flasher_Test/` | 测试项目 |
| `FORK_NOTES.md` | 由本仓库 `UPSTREAM.md` 取代 |

## 特别说明

- `ESP32_AP-Flasher/platformio.ini` 当前包含 `[env]`、`S2_CN`、两个 S3 环境（YellowAP / S3+C6 Nano）、
  C5 各环境，以及 S3 USB Dongle N16R8 的 `Dongle_S3_096_BLE_ONLY`（启用）与 C6/H2/TLSR 预留块（注释）。
- S3 USB Dongle 的接线、编译、发布状态见 `docs/S3USB_DONGLE.md`；三份详细技术文档
  （`pocket-dongle-s3-096-c6.zh-CN.md`、`radio-module-selection.zh-CN.md`、`porting-ap-to-new-board.zh-CN.md`）
  一并提供。
- 完整上游配置保存在 `docs/platformio.upstream.ini`，需要恢复其他 AP 环境时可以参考。
- `s2_no_ota.csv` 保留在 `ESP32_AP-Flasher/`，是无 OTA 分区表。
- 根目录 `.gitignore` 已加入白名单，确保 `firmware/*.bin`、`binaries/ZBS-AP/*.bin`、`binaries/YellowAP/*.bin`、`binaries/ESP32-C6/*.bin` 和 `ESP32_AP-Flasher/data/AP_FW_Pack.bin` 能正常入库。
- `resources/tagtypes/` 从上游 114 个定义精简为 74 个，编号不变；同步脚本只拉取白名单，见 `TAG_TYPES.md`。
