# tagtype 定义说明

OEPL-CN 只保留国内常见价签的 tagtype 定义，位于 `resources/tagtypes/`。

当前共 **74 个 JSON**。文件名就是价签上报的 `hwType`（十六进制），**编号保持上游原值，没有重排**。

---

## 保留范围

### Solum M2 / 早期 Solum

`00 01 02 03 04 05 11 12 22 26`

对应 M2 1.54/2.9/4.2/2.2/2.6/7.4 寸、UC8151 版本及 M2 2.7 寸。

### Solum M3 / nRF 兼容型号

`28 29 2A 2B 2C 2D 2E 2F 30 31 32 33 34 35 36 37 38 3C 40 41 42 43 44 45 46 47 48 49 4A 4B 4C 4D 4E 4F 53 90 91 92 93`

包含 M3 BWR / BWY 各尺寸、Peghook、200px 变体以及 RTL 版本。你手头的 nRF 价签如果沿用 M3 hwType，也在这个范围内。

### Hanshow（含 TLSR 型）

`54 55 56 57 58 59 5A 60 61 62 63 66 67 68 69 6A 6B 6C 6D 6E 6F 70 71`

其中 `57 58 59 63 69` 是 TLSR 型 Hanshow 定义，按你的要求一并保留。

### 其他

`F0` Solum 段码屏，`FA` ConfigMode。

---

## 已删除

| 分组 | ID | 原因 |
|---|---|---|
| Opticon / ST / HD150 | `06 07 08 09 21 27 50` | 非本次保留范围 |
| 通用大屏 | `72 73 74` | 未确认型号 |
| Chroma | `80 81 82 83 84 85` | 国内少见 |
| Gicisky / BLE | `B0 B1 B2 B3 B5 BA BB BD BE` | 国内少见 |
| 示例 / 实验 | `C0 C1 C2` | 非实际价签 |
| GFSK10 | `D0 D1 D2 D3 D4 D5` | 非本次保留范围 |
| TFT / 面板 | `E0 E1 E2 E3 E4 E5` | 非价签用途 |

---

## 为什么不重排编号

tagtype 编号不是 WebUI 里的显示序号，而是协议标识：

- 价签自己在 flash `0x19` 保存 tagtype；
- `AP_FW_Pack.bin` 按 tagtype 索引固件；
- `tag_types.h` 里的宏按 tagtype 定义；
- 文件名就是 `/tagtypes/<hwType>.json`。

重排会导致现有价签被识别成别的型号，并且会与现有 ID 冲突（例如 `0x80` 原是 Chroma，`0x08` 原是 Opticon）。要重排就必须同时改价签固件、AP 固件包和所有头文件，且失去与上游的兼容性，因此不做。

未保留型号接入时，WebUI 会显示 Unknown，这是预期行为。需要恢复某个型号时，只需从上游把对应 JSON 复制回 `resources/tagtypes/` 即可。

---

## AP 如何获取定义

`ESP32_AP-Flasher/data/tagtypes/` 只是占位目录。真正的 JSON 在运行时下载并缓存到 AP 的 LittleFS `/tagtypes/`。

三条下载路径都已指向本仓库：

1. WebUI 按需下载：`wwwroot/main.js`
2. WebUI “Update tagtype definitions” 按钮：`wwwroot/ota.js`
3. AP 固件补抓模板定义：`src/od_session.cpp`

统一格式为：

```text
https://raw.githubusercontent.com/hexesdesu/OEPL-CN/main/resources/tagtypes/<hwType>.json
```

注意上游代码原本硬编码 `master` 分支；OEPL-CN 使用 `main`，因此相关代码已同步修改。

如果 AP 里还残留旧缓存，需要在 WebUI 里勾选 “remove unused tagtype files” 后更新，或手动删除 `/tagtypes/` 下的 JSON。

---

## 同步注意

`scripts/sync_upstream.sh` 只同步上表中的 tagtype 白名单，不会把上游删掉的 Chroma/Gicisky 等定义重新带回来。

`repo` 配置同时被 OTA 发布检查使用。指向 OEPL-CN 后，AP 固件 OTA 发布列表会是空的，这是预期，因为 S2_CN 是无 OTA 固件。ZBS243 的 AP 固件包位于 `binaries/ZBS-AP/`，不受影响。
