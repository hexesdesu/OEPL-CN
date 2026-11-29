# YellowAP / S3+C6 Nano 固件

本仓库不再要求用户从上游 3.01 release 页面找固件。YellowAP（ESP32-S3 + ESP32-C6）和 ESP32-S3+C6 Nano AP 的固件已同步到 OEPL-CN，并由本仓库的 release 提供 OTA。

## 基线

- 上游：`OpenEPaperLink/OpenEPaperLink` release `3.01`（2026-11-26）
- 本仓库 release：`cn-3.01-yellow-r1`
- 发布固件未重新编译，MD5 与上游 3.01 发布资产逐一校验一致
- 源码仍以 `ffe29875` 为基线；对应 S3 编译环境已从备份恢复并验证可编译，但 release 仍使用上游预编译二进制

## 发布资产

| 文件 | 用途 |
|---|---|
| `ESP32_S3_16_8_YELLOW_AP.bin` | YellowAP 的 S3 app |
| `ESP32_S3_16_8_YELLOW_AP_full.bin` | YellowAP 的 16MB 整片镜像 |
| `ESP32_S3_C6_NANO_AP.bin` | S3+C6 Nano AP 的 S3 app |
| `ESP32_S3_C6_NANO_AP_full.bin` | S3+C6 Nano AP 的 16MB 整片镜像 |
| `bootloader_C6.bin` | C6 bootloader |
| `partition-table_C6.bin` | C6 分区表 |
| `OpenEPaperLink_esp32_C6.bin` | C6 radio 固件 |
| `OpenEPaperLink_esp32_C6uart0.bin` | 共享 UART0 板型使用的 C6 radio 固件 |
| `firmware_C6.json` | C6 radio OTA manifest |
| `firmware_C6_Uart0.json` | C6 radio UART0 变体 manifest |
| `binaries.json` | AP app 更新列表 |
| `filesystem.json` | WebUI 文件列表 |
| `files.json` | 完整清单 |

仓库内副本：

- `binaries/YellowAP/`：S3 app/full 与 C6 radio 资产
- `binaries/ESP32-C6/`：WebUI 读取版本和手动烧录用
- `firmware/` 中的 `binaries.json`、`filesystem.json`、`files.json`：release 元数据，与固件同目录

## 地址更新

AP 固件与 WebUI 的默认 repo 已统一为 `hexesdesu/OEPL-CN`：

- tagtype 定义：`https://raw.githubusercontent.com/hexesdesu/OEPL-CN/main/resources/tagtypes/<hwType>.json`
- release API：`https://api.github.com/repos/hexesdesu/OEPL-CN/releases`
- C6 radio manifest：`https://raw.githubusercontent.com/hexesdesu/OEPL-CN/main/binaries/ESP32-C6/firmware_C6.json`

上游代码原本把 tagtype、radio manifest 和 repo 链接里的分支写死为 `master`。本仓库默认分支是 `main`，相关硬编码已全部改为 `main`。

**价签固件 OTA 是例外**：`binaries/Tag` 已从本仓库裁剪，WebUI 里 `cfgautoupdate` 与 `flash.js` 的 Tag_FW_Pack 下载仍显式指向 `OpenEPaperLink/OpenEPaperLink/master/binaries/Tag/`。这是有意为之，避免价签升级时拿到 404。

## 使用方式

1. AP 刷入支持 OTA 的 YellowAP / S3+C6 Nano 固件。
2. 打开 WebUI 的 OTA 页面，Repo 保持默认值 `hexesdesu/OEPL-CN`。
3. 在 release 列表中选择 `cn-3.01-yellow-r1`。
4. ESP32 app 和 WebUI 文件系统从本仓库 release 下载。
5. C6 radio 更新时，AP 从本仓库 release 的 `firmware_C6.json` 获取 manifest 和二进制。

如果 AP 之前已经配置过其他 repo，需要在 OTA 页面手动改回 `hexesdesu/OEPL-CN` 并确认环境。

## 重新生成 release 元数据

```bash
python3 scripts/gen_cn_release.py <commit-sha>
```

脚本会读取 `binaries/YellowAP/` 和 `ESP32_AP-Flasher/data/`，写入 `firmware/`。发布 release 时需要上传 `firmware/` 下的三个 JSON，以及 `binaries/YellowAP/` 中的全部固件资产。
