# Pocket Dongle S3 0.96" → OpenEPaperLink 基站（C6 首发）

对应 env：`ESP32_AP-Flasher/platformio.ini` → `[env:Dongle_S3_096_C6]`

本文所有引脚都来自两处交叉验证，不是猜的：

- 原理图 `BoardDocs/ESP32-S3-0.96LCD (1).pdf`（网络标号）
- 供应商 demo `BoardDocs/demo/Arduino/lib/TFT_eSPI/User_Setup.h` 与 `examples/250428/SD-card-image/ImageDemo/ImageDemo.ino`

---

## 1. 这块板的硬件事实

| 项目 | 实际情况 | 影响 |
|---|---|---|
| 主控 | ESP32-S3，外挂 `W25Q128` 16MB Flash | Flash 够用 |
| PSRAM | **合封在 ESP32-S3 芯片内部**（典型 N16R8：16MB Flash + 8MB PSRAM）。原理图里 U1 画的是裸片符号，看不到独立 PSRAM 颗粒，属正常 | 已按 8MB 配置，见第 4 节 |
| 屏幕 | 0.96" ST7735S，80×160，`GREENTAB160x80`、BGR、反色开启 | 可用 |
| 屏幕背光 | LEDK → 10R 电阻 → 焊盘，**不接 GPIO** | 固件背光控制必须关掉 |
| TF 卡槽 | 6 根信号线全部上拉 10K 到 3.3V，卡检测脚(P9)接地 | 正好当射频模块连接器 |
| USB | 只有原生 USB（D+/D- 在 GPIO19/20），无串口芯片 | 必须开 USB CDC |
| 按键 | K1 → GPIO0（BOOT 键，10K 上拉） | 可进下载模式 |

### 屏幕引脚（GPIO10–14）

| LCD 信号 | GPIO | 备注 |
|---|---|---|
| SCLK | 10 | |
| MOSI / DIN | 11 | |
| CS | 12 | |
| DC | 13 | |
| RST | 14 | **原来固件把背光写死在 14，会打架** |
| LEDK | — | 经 10R 到焊盘，不受 GPIO 控制 |

### 屏幕：直接对齐上游的 Mini_AP_v4

上游 `[env:OpenEPaperLink_Mini_AP_v4]` 用的就是**同款 0.96" 80×160 ST7735**（`ST7735_GREENTAB160x80` + `TFT_INVERSION_ON` + `TFT_BGR` + `USE_HSPI_PORT`），所以不存在「界面按 172×320 做的、放不下」的问题——`ips_display.cpp` 里有大量 `if (tft2.width() == 160)` 分支专门处理这个尺寸（字号、光标、硬件型号 `hwType=0xE1`、背光反相等）。本 env 的显示宏就是照它抄的，只把四根 SPI 线换成这块板的 GPIO。

两者唯一的差别是背光：Mini_AP_v4 的背光接在 GPIO14 上（所以上游没定义 `TFT_BACKLIGHT`，走默认值），这块板的 GPIO14 是 LCD 的 RST、背光只到焊盘，因此这里显式 `-D TFT_BACKLIGHT=-1`。

### 外引焊盘（飞线触点）

| 焊盘 | GPIO | 焊盘 | GPIO |
|---|---|---|---|
| P22 | GP1 | P6 | GP40 |
| P23 | GP2 | P7 | GP41 |
| P21 | GP3 | P8 | GP42 |
| P24 | GP4 | P14 | GP43 |
| P25 | GP5 | P15 | GP44 |
| P26 | GP6 | P9 | GP45 |
| P27 | GP7 | P18 | VCC3.3 |
| P28 | GP8 | | |
| P29 | GP9 | | |

> 若这颗 die 是 8MB **Octal** PSRAM（N16R8 常见形态），GPIO33–37 会被 PSRAM 占用；这五根本来也没引到焊盘上，不影响本方案。GPIO0（BOOT）、GPIO19/20（USB）、GPIO43/44（UART0 日志）以及 45/46（strapping）同样不要挪用。

---

## 2. TF 卡槽当射频口：C6 接线

TF 卡槽的 6 根信号线，去掉电源后正好够一颗 ESP32-C6 当协处理器用（UART + EN + BOOT，共 4 根）。

| TF 脚 | 卡座定义 | ESP32-S3 | 接 C6 | 固件宏 |
|---|---|---|---|---|
| 3 | CMD | GPIO18 | **U0RXD** | `FLASHER_AP_TXD` = `FLASHER_DEBUG_TXD` |
| 2 | D0 | GPIO16 | **U0TXD** | `FLASHER_AP_RXD` = `FLASHER_DEBUG_RXD` |
| 5 | CLK | GPIO17 | **EN**（复位） | `FLASHER_AP_RESET` |
| 1 | CD/D3 | GPIO47 | **GPIO9**（BOOT） | `FLASHER_DEBUG_PROG` |
| 7 | D1 | GPIO15 | 备用 | — |
| 8 | D2 | GPIO48 | 备用 | — |
| 4 | VDD | 3V3 | 3V3 | — |
| 6 | VSS | GND | GND | — |

两个天然的好处：

- **BOOT 脚（GPIO47）板载 10K 上拉** → 空闲就是正常运行模式，只有主控主动拉低才进下载模式，不用额外电阻。
- **EN 脚（GPIO17）也是上拉** → 空闲不复位。

### 为什么是「共享一个串口」

C6 的 ROM 下载器只能走 U0。如果 AP 运行时用另一个 UART，就需要 8 根线（U0 两线 + U1 两线 + EN + BOOT + 电源），TF 卡槽放不下。

所以这里用 OEPL 的 `FLASHER_DEBUG_SHARED` 模式：**AP 通信和烧录共用这一对 UART**。烧录时固件会先 `Serial1.end()`、停掉 AP 收包任务，再把同一组 GPIO 交给 Serial2 跑 esp-serial-flasher，烧完重新初始化。

这个模式会自动去拉 **`C6_Uart0`** 版本的射频固件（而不是默认的 `C6`），见 `include/espflasher.h` 里的 `OTA_FW_JSON` 条件编译。

---

## 3. 编译与烧录

```bash
cd OpenEPaperLink/ESP32_AP-Flasher

pio run -e Dongle_S3_096_C6              # 编译
pio run -e Dongle_S3_096_C6 -t upload    # 固件（走原生 USB，会自己进下载模式）
pio run -e Dongle_S3_096_C6 -t uploadfs  # 文件系统，必须烧，否则网页 404
pio run -e Dongle_S3_096_C6 -t monitor   # 串口，115200
```

本机实测（espressif32 6.12.0 / Arduino 2.x）：

```
RAM:   17.1% (used 56156 bytes from 327680 bytes)
Flash: 28.2% (used 1328585 bytes from 4718592 bytes)
SUCCESS in 00:01:20
```

（这是开启 PSRAM 之后的数字；PSRAM 本身不计入上面这两个百分比，`ESP.getPsramSize()` 才是它的总量。）

`espflasher.cpp` 已经编译进去，`FlashC6_H2` / `C6firmwareUpdateTask` 符号都在 ELF 里，也就是说网页里的「烧录 C6」菜单是真实可用的。

首次上电流程：

1. 串口打印 `>` 和屏幕亮起（如果背光焊盘已接地）；
2. 固件发现没有射频 → 状态灯/屏提示；
3. 进网页 → **AP 配置页**里点「烧录 C6」，它会从 GitHub release 拉 `C6_Uart0` 固件，通过 TF 卡槽写进 C6；
4. 烧完自动重新连上，`AP Info` 表里 `Link` 字段出现 `legacy` 或 `v2` 就成功了。

---

## 4. PSRAM：合封在芯片里，按 8MB 配置

原理图上 U1 是裸片符号 `ESP32-S3`，旁边只有一颗外挂 `W25Q128`（16MB Flash），**看不到 PSRAM 颗粒**——这不代表没有 PSRAM：S3 的 R 系列（如 ESP32-S3R8）把 PSRAM 和 die 一起封在同一个 package 里，原理图上不会出现独立器件。供应商 ESP-IDF 工程里 `CONFIG_SPIRAM=False` 只是他们那个 U 盘 demo 没用到，不能当作硬件证据。

因此本 env 直接按 N16R8 配（开关集与上游 `[env:OpenEPaperLink_Mini_AP_v4]` 一致）：

```ini
-D BOARD_HAS_PSRAM
-D CONFIG_ESP32S3_SPIRAM_SUPPORT=1
-D CONFIG_SPIRAM_USE_MALLOC=1
board_build.arduino.memory_type = qio_opi
board_build.psram_type = qspi_opi
```

**实测（2026-11-13，COM75 烧录后）**：`GET /sysinfo` 返回 `"psramsize":8382519`、`"flashsize":16777216`，即 8MB PSRAM + 16MB Flash，配置正确。注意 `main.cpp` 里那几行 `SPIRam Total heap ...` 的打印是被注释掉的，串口不会自己打 PSRAM 大小，要看得用 `/sysinfo` 或自己加一行。

**上电自检**：可以看 AP 网页 `/` 的 `AP Info` 表里 `PSRAM` 一行，或直接 `curl http://<ip>/sysinfo`。也可以在固件里跑一次：

```cpp
Serial.printf("psram=%d, size=%u\n", psramFound(), ESP.getPsramSize());
```

如果实测为 0（说明这颗是纯 Flash 版本，如 N16 无 R），把上面 5 行删掉、`board_build.arduino.memory_type` 改回 `qio_qspi` 重新编译即可，其余配置不用动；此时图片上传会不可用（`pendingupload.cpp` 先查 `MALLOC_CAP_SPIRAM`），只能跑文字/二维码这类小内容。

### 4.1 PSRAM 到底在干什么

**它不是缓存，是画布 + 队列。** 固件里有四类占用，按重要性排：

**① 渲染画布（最大头，也是"必须有 PSRAM"的唯一硬理由）**

`src/content/content_draw.inl:245` 的 `initSprite()` 先试 **16bpp**：

```cpp
spr.setColorDepth(16);
spr.createSprite(w, h);          // w*h*2 字节，全在 PSRAM
if (spr.getPointer() == nullptr) { wsErr("low on memory. Fallback to 8bpp"); ... }
```

也就是**按标签分辨率开一张全彩帧缓冲**。这不是"有点大"，而是 S3 的 320KB 内部 RAM 根本放不下：

| 标签 | 画布 16bpp | 8bpp 回退 | 输出位平面 1bpp | 单次转换峰值* |
|---|---|---|---|---|
| 2.9" 296×128 | 74 KB | 37 KB | 4.7 KB | ~0.16 MB |
| 4.2" 400×300 | 234 KB | 117 KB | 15 KB | ~0.5 MB |
| 7.5" 800×480 | **750 KB** | 375 KB | 48 KB | **~1.6 MB** |
| 13.3" 960×680 | **1.27 MB** | 640 KB | 82 KB | **~2.7 MB** |

\* 峰值＝两块全尺寸画布（180° 旋转时会 `initSprite(sprCpy, ...)` 再开一张，见 `content_json.inl:222`）
＋ 输出位平面（2bpp 时翻倍）＋ G5 压缩输出缓冲（`ps_malloc(buffersize+16384)`，`makeimage.cpp:191`）。
BLE/OD 那条路还要再加一份：`odWireImage()` 分配整幅平面、`odCompress()` 再分配一份等长缓冲（`od_session.cpp:732/760`）。

**② 待发图队列**

`include/pendingupload.h` 里写死了预算：

```cpp
#define IMAGE_UPLOAD_MAX_SIZE      (1024 * 1024)   // 单次上传上限 1MB
#define IMAGE_UPLOAD_BUDGET        (4 * 1024 * 1024)// 所有在收/在等的图，最多 4MB
#define IMAGE_UPLOAD_PSRAM_RESERVE (1024 * 1024)   // 永远留 1MB 给"转换时那张画布"
```

价签是睡着的，可能几小时才醒一次，图要等它来取。但**这个队列不会长期占着 PSRAM**：
`spillPendingUpload()` 对等待超过 **60 秒**（`PENDING_UPLOAD_SPILL_MS`）的图，会整份写进 LittleFS
（`PENDING_UPLOAD_SPILL_MS` 在 `include/pendingupload.h:35`），然后 `freeUploadBuffer()` 释放 PSRAM。
4MB 是"同时有大量上传在路上"时的**上限保护**，不是常驻需求。

**③ 字体缓存**：`.vlw` 字体整份载入 PSRAM（`content_draw.inl:71` 的 `ps_malloc(size)`），
gz 压缩的还要先解压。

**④ HTTPS / BLE 的临时缓冲**：mbedTLS 两个 16KB 收发缓冲（拉 GitHub 内容、OTA）、
Miniz 的 `tdefl_compressor` 结构体。

### 4.2 "只传图"和"跑渲染"是两码事（2MB 到底行不行）

上面那张表是**服务器端渲染内容**（文字/JSON/天气/日历）的峰值。如果只做"传图"——即给 AP 一张现成的
位图（JPEG），它只负责解码、抖动、压缩——峰值会低一大截。以 960×640 为例：

> 注意：**AP 不收位平面**，只收 JPEG。见 4.3 节的 L3。

| 路径 | 峰值组成 | 960×640 | 2MB PSRAM |
|---|---|---|---|
| ① **只传图**（`ImageUrl` 拉 JPEG，AP 只解码+抖动） | 一张画布 + 位平面 + G5 | ≈ **1.4 MB** | ✅ 可行 |
| ② **网页上传大图**（`/imgupload`） | 上传缓冲（≤1MB，留在 PSRAM 等转换）+ ① | ≈ 1.7 MB | ⚠️ 边界，大图会 `409 Busy` |
| ③ **服务器端渲染内容** | 画布（180° 旋转时两张）+ 位平面 + 字体 | ≈ 2.6 MB | ❌ 需 4MB |

关键在于 `jpg2buffer()` 有一整条**降级链**（`makeimage.cpp:43-56`）：

```cpp
spr.setColorDepth(16);  spr.createSprite(w, h);   // 1.23MB @960x640
if (!spr.getPointer()) { spr.setColorDepth(8);  spr.createSprite(w, h); }  // 614KB
if (!spr.getPointer()) { spr.setColorDepth(1);  spr.createSprite(w, h); }  // 75KB
```

所以"2MB 跑 960×640 传图成功"完全成立——而且很可能你当时跑的是 **8bpp 画布（614KB）**而不是 16bpp，
电子纸上肉眼几乎看不出差别。**判据：网页 Log 里出现 `low on memory. Fallback to 8bpp` 就说明已经降级过。**

真正会把 2MB 打死的是这三件事，都和"传图"无关：

1. **服务器端渲染 7.5" 以上且需要旋转**：两张 16bpp 画布 1.5MB 起步。
2. **并发**：`contentRunner()` 每秒都在跑，传图解码时后台可能同时在渲染另一个标签的内容。
3. **大图上传统**：预算 `min(4MB, psram/2)` 在 2MB 机器上是 1MB，且要求预留 1MB，所以 >0.8MB 的图会被拒。

**修正结论**：

| 容量 | 能做什么 | 建议 |
|---|---|---|
| 2MB | 纯传图（≤960×640 单张）可行；渲染大屏会降级到 8bpp/1bpp 或失败 | ⚠️ 当"图床 + 中继"够用，别指望跑渲染 |
| 4MB | 渲染 7.5" 可以；13.3" 需降级 | ✅ 自画板的推荐下限 |
| **8MB** | 全尺寸 16bpp 渲染，与上传/并发不打架 | ✅ 官方硬件配置，本 env 同款 |

**为什么网页上看着占用很少？** 一是显示的是**空闲量**（`web.cpp:142` 的 `sys["psfree"] = ESP.getFreePsram()`）；
二是这些缓冲全是**瞬时**的：渲染完 `deleteSprite()`、转换完 `freeUploadBuffer()`、等 60 秒后 `spillPendingUpload()` 落盘；
三是 `main.cpp:109` 的 `heap_caps_malloc_extmem_enable(64)` 让 >64 字节的分配**优先落 PSRAM**，
所以内部 RAM 的 26% 和 PSRAM 占用是分开算的，PSRAM 扛了绝大部分动态分配，但都不常驻。

顺带说明：代码里**没有"必须 8MB"的检查**，唯一的硬性要求是 `psramInit()` 成功（`main.cpp` 里失败即 `while(1)`）。
8MB 是上游的硬件选型结论，不是运行时门槛。

---

### 4.3 "渲染外置"与"中继"：OEPL 原生有哪些路

"由 A 渲染、由 B 发射"不是新想法，代码里已有三层现成机制，粒度从粗到细：

| 层 | 机制 | 传的是什么 | 触发者 |
|---|---|---|---|
| L1 | `resendCurrentImage()`（`contentmanager.cpp:197`） | `/current/<mac>.raw`，**已压好的位平面** | 源图没了 / 强制刷新 / 标签重启 |
| L2 | 多 AP 的 external data avail（`newproto.cpp:350`） | 同上，**AP 之间用 HTTP 拉** | 标签 checkin 引起的 UDP 广播 |
| L3 | `contentMode 7` ImageUrl（`contentmanager.cpp:499`） | **JPEG**，本机解码抖动 | 每 `interval` 分钟 |

L2 才是一般意义上的"一台渲染、一台发射"：`taginfo->isExternal` 标记"这个标签当前不归我"，本机生成新图后
不排队，而是 `udpsync.netSendDataAvail()` 广播元信息；听得见该标签的那台 AP 收到后由
`prepareExternalDataAvail()` 直接 `HTTPClient` 拉 `http://<peer>/getdata?mac=&md5=`，404 再退到
`/current/<mac>.raw`，落成 `.pending` 走正常下发。**接收方拉的是成品，一次渲染都不做。** 但它面向 AP 漫游
与多 AP 覆盖，触发权在标签的 checkin 上，不是"A 推给 B、B 立刻发"。

L3 是第三方渲染器唯一干净的入口：`getImgURL()`（`content/image/content_image.inl:4`）只认 **JPEG**——全仓只有
`TJpg_Decoder`，没有 PNG 解码器——请求会带 `X-ESL-MAC` 头。所以 S3 渲染、S2 转发可以做到零改动，S3 只要
按 MAC 返回一张 JPEG。

| 想要的形态 | 支持吗 | 代价 |
|---|---|---|
| S3 出 JPEG，S2 拉下来转发 | ✅ 零改动，走 L3 | S2 仍要解 JPEG，**PSRAM 省不掉** |
| S3 出位平面，S2 原样转发 | ❌ 没有入口（L2 最接近，但要求两端都是 OEPL AP 并复刻 `.raw` 容器） | 要加代码 |
| 一台只做射频、完全不渲染 | ✅ L2 | 只在 AP↔AP 之间成立 |

### 4.4 不带 PSRAM 的 ESP32 能"纯传图"吗

**现状下不能，一行不改跑不起来。** 三条硬证据：

1. `platformio.ini` 的 21 个 env **全部** `-D BOARD_HAS_PSRAM`，上游没有一条无 PSRAM 的构建路径（连注释掉的旧配置也是）。
2. 输出缓冲全走 `ps_malloc`（= `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`），没有 PSRAM 直接返回 NULL：
   `makeimage.cpp:191/315/317/456`、`od_session.cpp:758/760`、`content_draw.inl:71`。
3. `/imgupload` 预算是 `min(4MB, psramSize/2)`（`pendingupload.cpp:33`），无 PSRAM 时恒为 0，任何上传都被拒。

`main.cpp:100` 的 `psramInit()` 失败即 `while(1)` 在 `#ifdef BOARD_HAS_PSRAM` 里，所以不定义宏不会卡死，
但接下来每一次分配都会失败。

关键认识：**门槛不在"传"，在"把这张图解码出来"。** 输入只要是 JPEG，就必须有一张全尺寸画布：

| 标签尺寸 | 1bpp 画布 | 无 PSRAM（~320KB DRAM） |
|---|---|---|
| 2.9" 296×128 | 4.7 KB | ✅ 轻松 |
| 4.2" 400×300 | 15 KB | ⚠️ 8bpp 画布 120KB，勉强 |
| 7.5" 800×480 | 48 KB | ❌ 8bpp 384KB 超了 |
| 13.3" 960×640 | 77 KB | ❌ |

真想省掉 PSRAM，唯一的路是**让输入就是位平面**：加一档 contentMode，从 URL 拉 76,800 字节直接写进
`/current/<mac>.raw`，跳过 `jpg2buffer()` 整条链。此时峰值只剩位平面 + deflate 输出，无 PSRAM 的 ESP32 也够。
改动集中在 `contentmanager.cpp` 的 `switch` 与 `prepareDataAvail()`。

### 4.5 2MB PSRAM 管 ≤4.2" 的价签，够不够

**够，而且余量约一倍。** 注意这一节按 **ESP32-S2 + 2MB PSRAM** 讨论（不是本板的 S3 N16R8）。
4.2" 是 400×300，所有缓冲按这个尺寸算：

| 项目 | 4.2"（400×300） | 出处 |
|---|---|---|
| 16bpp 画布 | 234 KB | `initSprite()` 首选档 |
| 180° 旋转的临时画布 | +234 KB | `content_json.inl:222` 会再开一张同尺寸 |
| JSON 内嵌图 | +最多 234 KB | `sprDraw`（`content_json.inl:319`）按图自身尺寸开 |
| 位平面 1bpp / 2bpp | 15 / 30 KB | `spr2buffer()` 输出 |
| 字体缓存 | < 50 KB | VLW 都几 KB，最大 7 KB |
| 上传缓冲 | 典型 30–80 KB | 上限被 `min(4MB, psram/2)` = 1MB 卡住 |
| 排队待发的成品 | 每张 5–20 KB | `taginfo->data`，>64B 走 PSRAM |

- 典型（文字模板、无旋转）：**≈ 0.3 MB**
- 最坏（180° 旋转 + 满幅内嵌图 + 一张大上传）：**≈ 1.6 MB**

2MB 都装得下。`initSprite()` 还有 16→8→1bpp 降级链，到极限是"糊"不是"崩"。

**这不是纸面推演**：上游 `[env:OpenEPaperLink_Nano_AP]` 就是 `board=lolin_s2_mini`
（ESP32-S2，4MB flash + 2MB PSRAM，`-D SAVE_SPACE`），一台在售的 2MB 机型。

内存需求与芯片无关，S2 与 S3 的差别在别处：

| | ESP32-S2（2MB） | ESP32-S3（本板 8MB） |
|---|---|---|
| 核 | 单核 240MHz | 双核 240MHz |
| PSRAM 总线 | QSPI ×4 | OPI ×8 |
| 蓝牙 | **无** | BLE 5.0 |
| 参考机型 | `OpenEPaperLink_Nano_AP` | 各 N16R8 env |

1. **单核。** WiFi 协议栈和渲染抢同一个核，`jpg2buffer()` 期间 web UI 会顿一下（4.2" 约 0.3–0.8s，可接受）；
   7.5" 以上开始影响 checkin 节奏。所以"≤4.2""这个前提在 S2 上比在 S3 上更有意义。
2. **没有蓝牙。** S2 硬件就没有 BT，`HAS_BLE_WRITER` 与 OpenDisplay 价签在 S2 上不存在。
3. **QSPI 带宽只有 S3 OPI 的一半。** `spr2buffer()` 是逐像素读写画布，S2 上明显更慢——这也是 Nano_AP 要
   `-D SAVE_SPACE`（编掉 G5 编码器、砍模板）的原因。

峰值之外还要盯的三件事：

1. **别混入大屏。** 挂一张 7.5"（800×480），16bpp 双画布就 1.5MB，2MB 立刻见底。要么物理分开，要么关掉 180° 旋转。
2. **`/imgupload` 上限变成 0.9MB。** `allocUploadBuffer()` 要求空闲 PSRAM ≥ size + 1MB 预留，2MB 机型上 >0.9MB 的 JPEG 会被 409。4.2" 的图 30–80KB，无感，但别直接传手机原图。
3. **碎片。** PSRAM 没有 MMU，长跑后大块分配会先失败。判据仍是 Log 里的 `Fallback to 8bpp`。

**结论**：S2 + 2MB 管 ≤4.2" 可行，有上游量产机型背书；但一旦要 BLE 价签，S2 直接出局。
若一定要在 S3 上做 2MB，那是另一条路：**N8R2**（8MB flash + 2MB PSRAM），
`memory_type` 用 `qio_qspi`、配 `8MB_partition table.csv`（固件 1.81MB 装进 2.5MB app）。


### 4.6 不接 2.4G 模块时实测（BLE-only 场景）

COM75 实烧 `Dongle_S3_096_C6`（未接任何射频模块）的结果：

| 项 | 结果 |
|---|---|
| 启动 / 复位 | 正常，无 panic / abort |
| PSRAM | 8MB（`/sysinfo` 的 `psramsize`） |
| Wi-Fi | 连上已保存的 SSID，`/` 返回 200 |
| 射频 | 串口刷 `ping failed`、`No answer from the radio at all`，`radio wiring test` 跑一轮后继续重试 |
| AP 状态 | `apstate = 0`（`AP_STATE_OFFLINE`），**不会**自动转 `NORADIO` |
| BLE writer | `BLE task started`；`config.ble` 默认 0，需在网页 AP 配置里勾上 |
| **下发任务** | **全部失败**（AP 价签、BLE 价签都一样），原因见下 |

### 为什么「不下发」：contentRunner 被状态卡死

`main.cpp:239`：

```cpp
if (intervalContentRunner.doRun() && (apInfo.state == AP_STATE_ONLINE || apInfo.state == AP_STATE_NORADIO)) {
    contentRunner();
}
```

只有 `ONLINE` 或 `NORADIO` 才跑内容生成器。板子停在 `OFFLINE`/`FAILED` 时，`contentRunner()` 一次都没执行过，于是：

- **AP 价签**：`pendingupload` 队列永远空，没有内容可以发；
- **BLE 价签**：`ble_filter.cpp` 的 `compress_image()` 第一行就是 `getQueueItem(address, 0)`，拿不到就打印 `blockrequest: couldn't find taginfo ...` 并 `return 0`，上传当场中止。

注意 BLE 写入本身并不看 `apInfo.state`（`ble_writer.cpp` / `od_session.cpp` / `newproto.cpp` 里没有 `apInfo.state` 判断），它只是**需要 contentRunner 把图先做出来放进队列**。所以"BLE 不依赖射频"这个说法只对了一半：链条前面那一环是卡着的。

### 为什么 `checkRadio()` 没识别出「没有射频」

```cpp
#ifdef BLE_ONLY
    return false;                                    // ← 编译期判定无射频
#endif
digitalWrite(FLASHER_AP_TXD, LOW);
if (digitalRead(FLASHER_AP_RXD) != LOW) return true; // 期望 RX 跟着 TX 变
```

它靠「短接 TXD↔RXD 看 RX 是否跟随」来判断。**这块板 TF 座的 6 个信号脚全都带 10K 上拉**，RXD 恒为高，于是代码认定"射频存在"，接着 `bringAPOnline()` 失败，永远进不了 NORADIO。

### 两种解法

| 方案 | 做法 | 代价 |
|---|---|---|
| **A. 加 `-D BLE_ONLY`**（推荐做测试用） | 见 `[env:Dongle_S3_096_BLE_ONLY]`，实测 `apstate` 变 7、串口打印 `Working without radio` | 编译期彻底去掉射频路径，**接上 C6 后必须换回 `Dongle_S3_096_C6`** |
| **B. 短接 TF 2 脚（GPIO16）与 3 脚（GPIO18）** | 用 `Dongle_S3_096_C6` 固件即可，`checkRadio()` 会看到短接 → `Working without radio` → NORADIO | 需要一根飞线；装上 C6 前必须拆掉，否则 TX 会被拉低 |

> **AP 价签（2.4G / ZBS243）没有模块就是发不出去的**——NORADIO 只解决"图做不出来"，不解决"没有射频发射器"。它能让 BLE 价签正常收图，也让 AP 价签先把内容排进队列，等 C6 到位后补发。

### 实测（换 `[env:Dongle_S3_096_BLE_ONLY]` 之后）

```
Working without radio
queue item added, first in line
queue: total 1 elements
BLE Connecting to: 37:61:43:EA:A8:41
BLE CMD 200 / BLE Upload done
```

标签库里 `1337376143EAA841`（hwType 0x55，ATC BLE OEPL 固件）的 `updatecount` 变成 2，`/get_ap_config` 的 `apstate` 是 7。即 BLE 下发全链路（contentRunner 出图 → 入队 → BLE 连接 → 分包 → 收尾）已经跑通。

---

## 5. 换别的芯片（保留接入可能）

接线不用动，只改 `platformio.ini` 里的这几个宏：

| 射频芯片 | 要改的宏 | 说明 |
|---|---|---|
| **ESP32-C6**（当前） | `-D C6_OTA_FLASHING -D FLASHER_DEBUG_SHARED` | 4 根线，共享 UART |
| ESP32-H2 | `-D HAS_H2` 替换 `C6_OTA_FLASHING` | 同样 4 根线，固件清单自动变 `H2` |
| TLSR825x | `-D HAS_TSLR -D FLASHER_AP_SWS=<引脚>` | **只要 1 根 SWS 线**，不用 UART；TF 卡槽的 6 根线绰绰有余 |
| A7105（汉硕） | 无 | OEPL **没有** A7105 驱动，见下 |

### 关于 A7105 / 汉硕原厂协议

查了一遍代码：OEPL 里只有 `oepl-definitions.h` 的 `HS_NEBULAR_*`（0x60–0x62）这几个**汉硕 Nebular 标签类型**，它们是 2.4G 802.15.4 的，走现有射频协议就能支持；**没有 A7105（Sub-GHz）的任何驱动**。

要做 A7105，等于自己实现一个 `RadioTransport`（`include/radiotransport.h` 里那套 `ping / requestInfo / sendBlock / sendDataAvail` 接口），工作量不小。建议：

- A7105 用 SPI（CSN/SCLK/MOSI/MISO + GDO），**接飞线焊盘**（GPIO1–9 或 GPIO40–45），不要占 TF 卡槽；
- TF 卡槽保持给 2.4G 射频；
- 两套射频可以共存，`serialap.cpp` 里的 `AP_PROCESS_PORT` 已经预留了多端口的结构。

---

## 6. 本次对上游代码的改动

两处，都不影响原板子（不定义对应宏时行为完全不变）：

`src/ips_display.cpp`
- `TFT_BACKLIGHT` / `YELLOW_SENSE` 改为 `#ifndef` 包裹，允许从 `platformio.ini` 覆盖；
- 所有使用点加 `#if TFT_BACKLIGHT >= 0`，支持 `-D TFT_BACKLIGHT=-1` 表示「背光不受 GPIO 控制」。

`src/leds.cpp`
- `setBrightness()` / `updateBrightnessFromConfig()` 里的 `ledcSet(1, config.tft)`（背光 PWM 通道 1）加同样的条件：`TFT_BACKLIGHT` 为 `-1` 时不调用。
- 不改的话，上电会打 `E ledc: ledc_set_duty(725): LEDC is not initialized`：通道 1 在 `ips_display.cpp` 里被跳过了初始化，但 leds.cpp 仍往它写占空比。

原行为完全不变（不定义时仍是 GPIO14 / GPIO38）。

> 为什么必须改：这块板 GPIO14 是 **LCD 的 RST**。原代码会把 14 当背光做 `pinMode(OUTPUT)` + LEDC PWM，等于一直给屏幕复位脚喂 PWM，屏幕永远点不亮。
