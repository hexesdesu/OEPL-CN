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
├─ firmware/             # 已编译好的 S2_CN 发布固件
├─ patches/              # 可回传上游的补丁
├─ docs/                 # 中文文档与完整上游配置备份
├─ scripts/              # 同步和构建脚本
└─ UPSTREAM.md           # 上游基线与同步策略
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

刷机前请先阅读 `firmware/README_烧录说明.txt`。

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

---

## 与上游的关系

- 上游项目：<https://github.com/OpenEPaperLink/OpenEPaperLink>
- 用于 PR 的 fork：<https://github.com/hexesdesu/OpenEPaperLink>
- 本仓库上游基线：`ffe29875`
- 本仓库导入了以下 fork 提交的结果：
  - `a15dc6cd`：修复 ZBS243 AP 自动刷机 `failed to connect`
  - `f8ce16d6`：添加 S2_CN 编译环境

本仓库不会修改 OEPL 协议、公共头文件和 tag type 定义，只做目录裁剪、编译配置、中文文档和发布管理。

---

## 已知限制

- 无 OTA：S2_CN 使用单 app 分区，升级需要重新烧录。
- TLSR8359 暂未纳入支持矩阵。
- C6/H2 AP 保留为可恢复配置，但不在默认编译目标里。
- 上游更新后需要手动同步白名单文件，不能盲目整仓合并。

---

## 许可

遵循上游 OpenEPaperLink 的开源许可，见 [LICENSE](LICENSE)。
