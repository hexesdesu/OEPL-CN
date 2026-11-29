# 射频模块选型：ESP32-C6 还是 ESP32-H2

适用场景：给 Pocket Dongle S3 0.96"（或自画载板）选一颗跑 OEPL 射频固件的 2.4G 模块，
通过 TF 卡槽 / 飞线焊盘与 ESP32-S3 相连。

结论先说：**两个都能用，优先 C6，Flash 直接买 4MB，别为省几分钱选 2MB。**

---

## 1. 硬性要求（不满足就不工作）

| 要求 | 原因 |
|---|---|
| 必须是 **ESP32-C6 或 ESP32-H2** | `ARM_Tag_FW/OpenEPaperLink_esp32_C6_AP` 只编这两个 target，且依赖 `esp_ieee802154`。C3 没有 802.15.4，不行 |
| Flash **≥ 1MB 给 app**，整体 ≥ 2MB | app 本体 336KB（C6）/ 332KB（H2），1MB 分区占 33%；再小就得改分区表 |
| 必须能引出 **UART0 的两根脚** | ESP32 的 ROM 下载器只能走 U0，而 AP 侧只有一组线（烧录 + 通信共用）。见下表 |
| **EN（CHIP_PU）和 GPIO9（BOOT）可控** | 进下载模式靠这两根，缺一不可 |
| 用 **天线座版本（-1U）** | 板载 PCB 天线的 -1 版本天线区必须净空，塞进卡座旁边等于废掉。注意是 **W.FL / MHF III**，不是 U.FL |

| 芯片 | U0TXD | U0RXD | BOOT |
|---|---|---|---|
| ESP32-C6 | GPIO16 | GPIO17 | GPIO9 |
| ESP32-H2 | GPIO24 | GPIO23 | GPIO9 |

引脚取自本地 ESP-IDF v5.5.2：`soc/esp32c6/include/soc/uart_pins.h`、`soc/esp32h2/include/soc/uart_pins.h`。

> 这两根脚的位置决定了**载板怎么走线**，也是 C6 与 H2 唯一不能直接互换的地方。
> 模组封装是 pin-to-pin 兼容的（C3/C6/H2 的 MINI-1 都是 53 pad 同布局），
> 但同一个焊盘在 C6 上是 GPIO16、在 H2 上是别的信号 —— **封装兼容 ≠ 功能兼容**。
> 想一板通吃两颗芯片，就在 UART 两条线上各留一组 0Ω 跳线。

## 2. 两颗芯片的实际差异

| 项 | ESP32-C6 | ESP32-H2 |
|---|---|---|
| 射频 | Wi-Fi 6 + BLE 5 + 802.15.4 | BLE 5 + 802.15.4（**无 Wi-Fi**） |
| U0 引脚 | 16 / 17 | 24 / 23 |
| 上游共享串口固件 | `firmware_C6_Uart0.json`（4inchAP profile） | 普通 `firmware_H2.json` |
| 为什么是这个 profile | 4inchAP 把 UART1 路由到 16/17，正好压在 U0 上 | H2 默认就是 LilyGo profile，UART1 走 24/23，天然压在 U0 上 |
| 常见 Flash 规格 | N4（4MB），少数 N8 | H2S（2MB）、H4S（4MB） |
| 价格 / 功耗 | 略贵、略高 | 便宜、更低 |

`OTA_FW_JSON` 的取法见 `ESP32_AP-Flasher/include/espflasher.h`：
只有 C6 才有 Uart0 变体，H2 用普通清单（上游注释里明确写了原因，LilyGo T-Panel）。

两个 bin 我比对过：`OpenEPaperLink_esp32_C6.bin` 与 `..._C6uart0.bin` 长度相同、**只差 70 个字节**，
就是同一份源码换了 UART 引脚常量。

## 3. 关于「2MB 够不够」

**够，但不是插上就能用。** 分三层看：

### 3.1 容量上绰绰有余

| 镜像 | 大小 | 分区 |
|---|---|---|
| `OpenEPaperLink_esp32_C6.bin` | 336 KB | factory，1MB，占 33% |
| `OpenEPaperLink_esp32_H2.bin` | 332 KB | 同上 |
| `OpenEPaperLink_esp32_H2tbr.bin` | 293 KB | 同上 |

射频固件还**完全不用 littlefs**（源码里没有一处 littlefs / spiffs / esp_partition 调用），
上游分区表里那块 3008K 的 littlefs 是纯占位。堆那边有 `CACHE_HEAP_RESERVE = 48KB` 保底，
blockcache 按剩余堆动态分配，C6 的 512KB / H2 的 320KB 都够。

### 3.2 但 4MB 的分区表放不进 2MB 芯片

上游 `partition-table_C6.bin` 的布局是：

```
nvs     0x009000   24KB
factory 0x010000  1024KB
littlefs 0x110000 3008KB   → 结束在 0x400000（4MB）
```

拿到 2MB 模块上会有两道坎：

1. **构建期**：`CONFIG_ESPTOOLPY_FLASHSIZE_2MB` + 4MB 分区表 → `gen_esp32part.py`
   直接 `InputError: Partitions tables occupies 3.0MB ... does not fit in configured flash size`。
2. **运行期**（直接用上游 bin 烧进去的情况）：引导会拒绝。
   `bootloader_support/src/flash_partitions.c:26`：

   ```c
   uint32_t chip_size = g_rom_flashchip.chip_size;
   if (pos->offset > chip_size || pos->offset + pos->size > chip_size) {
       ESP_LOGE(TAG, "partition %d invalid - offset 0x%x size 0x%x exceeds flash chip size 0x%x", ...);
       return ESP_ERR_INVALID_SIZE;   // → "Failed to verify partition table" → 不启动
   }
   ```

   也就是开机就停在引导日志，连 app 都不进。

### 3.3 真要用 2MB，需要自己出一套固件

1. `sdkconfig.defaults`：`CONFIG_ESPTOOLPY_FLASHSIZE_2MB=y`
2. 分区表换成 2MB 版。H2 上游已经带了 `partitions_2MB.csv`（1MB app + 960K littlefs，
   正好 0x200000）；C6 抄一份即可
3. 重新编译，得到自己的 `bootloader / partition-table / app` 三个 bin
4. 改 `firmware_C6.json` 里的文件名和版本号
5. 把 4 个文件塞进 AP 的 LittleFS，或自建一个 release 仓库，让 AP 的「烧录 C6」指向它

前四步都是常规操作，**麻烦的是第五步**：AP 端 `FlashC6_H2()` 是从 `config.repo` 拼 URL 下载清单的，
默认指向上游 release。要用自己的 2MB 固件，就得自己托管，并且注意
LittleFS 单文件名上限 32 字符（`espflasher.cpp` 里的 `stagingPath()` 就是在绕这个坑）。

**所以：除非 4MB 买不到，否则别选 2MB。**

## 4. 和 sub-GHz（CC1101）的关系

C6/H2 的射频固件里有一个**真的 sub-GHz 通路**：`cc1101_radio.c` +
`CONFIG_OEPL_SUBGIG_SUPPORT`（两个 sdkconfig 里默认都是 `y`）。CC1101 挂在**模块**的 SPI 上：

| 信号 | 默认 GPIO（Kconfig） |
|---|---|
| MISO / MOSI / SCK / CSN | 7 / 1 / 0 / 4 |
| GDO0 / GDO2 | 5 / 6 |

初始化失败不致命：`SubGig_radio_init()` 返回错误后只是把 `curSubGhzChannel` 置 `NO_SUBGHZ_CHANNEL`，
打印 `CC1101 not detected`，其余功能照跑（所以裸模块能正常启动）。

但它需要 **6 根信号线**，而 TF 卡槽在占用 TX/RX/EN/BOOT 之后只剩 D1/D2 两根。
所以 CC1101 不能作为"第五种载体"单独插卡槽：它是协处理器的**附属外设**，
必须和 C6/H2 长在同一块板子上（那时 TX/RX/EN/BOOT 也占了 4 根，6+4 远超 6 个信号触点）。
结论：sub-GHz 走飞线焊盘另做一块，别挤卡槽。

另外要纠正一个常见误解：**A7105 是 2.4GHz 芯片**（2400–2483.5MHz，FSK/GFSK，SPI 接口），
不是 sub-GHz。汉硕那套 A7105 协议和 `CONFIG_OEPL_SUBGIG_SUPPORT` / CC1101（433/868/915）没有关系，
只能自己实现驱动。至于它挂在谁身上，见第 6.4 节。

## 5. 采购建议

| 场景 | 选型 |
|---|---|
| 只想让 AP 跑起来、以后可能要 sub-GHz | **ESP32-C6-MINI-1U-N4**（4MB，外置天线座） |
| 只做 2.4G、想省成本 | ESP32-H2-MINI-1U-H4S（4MB）；2MB 的 H2S 只在现有库存时用 |
| 想一板兼容两颗芯片 | 同一块载板 + UART 两条线留 0Ω 跳线，固件按 `C6_OTA_FLASHING` / `HAS_H2` 分别编 |

---

## 6. 四选一（C6 / H2 / TLSR825x / A7105）的触点契约

前提：卡槽里**一次只插一种模块**，四个选项各自做一张载板，外形与 8 只触点完全一致。

这样就不需要为"共存"留余量，可以把 8 个触点定死成一套契约。**关键在于：S3 那五根引脚
（47 / 16 / 18 / 17 / 15）在四种载体上完全不变，只是功能换名。** 换模块不用改固件引脚配置，
只改编译开关。

| 卡脚 | 卡座名 | S3 GPIO | C6-MINI-1U | H2-MINI-1U | TB-03F（TLSR8250） | A7105 模块 |
|---|---|---|---|---|---|---|
| 1 | DAT2 / CD | **47** | IO9（pin 23，BOOT） | GPIO9（BOOT） | **SWS** | **SCS**（11） |
| 2 | DAT3 | **16** | TXD0（pin 31 = GPIO16）→ S3 RX | GPIO24（U0TXD）→ S3 RX | **TX** → S3 RX | **SDIO**（14） |
| 3 | CMD | **18** | RXD0（pin 30 = GPIO17）← S3 TX | GPIO23（U0RXD）← S3 TX | **RX** ← S3 TX | **GIO1**（16） |
| 4 | VDD | 3V3 | 3V3（pin 3） | 3V3 | 3V3 | 3V3 |
| 5 | CLK | **17** | **EN（pin 8）** | **EN / CHIP_PU** | RESET（可选） | **SCK**（12） |
| 6 | VSS | GND | GND（pin 1/2/11/14/36~53） | GND | GND | GND |
| 7 | DAT0 | **15** | IO18（pin 24，备用） | 备用 | 备用 | **GIO2**（17） |
| 8 | DAT1 | **48** | IO19（pin 25，备用） | 备用 | 备用 | 备用 |

注意 C6 与 H2 的 UART0 默认脚不同（16/17 vs 23/24），**同一块载板不能两颗通用**，要么做两块，
要么 UART 两条线各引一份、用 0Ω 跳线选择（见第 5 节）。

### 6.1 线数核对

| 模块 | 必需信号 | 用了几只触点 | 富余 |
|---|---|---|---|
| ESP32-C6 / H2 | TX, RX, EN, BOOT | 4 | 2 |
| TLSR825x | TX, RX, SWS | 3 | 3 |
| A7105 | CS, SCK, SDIO, GIO1, GIO2 | 5 | 1 |

A7105 用 **3 线 SPI**（SDIO 双向）刚好塞得下；如果用 4 线 SPI（4 根 + 2 个 GIO = 6），也还在 6 个信号触点之内。

### 6.1.1 A7105 的 SCK 为什么放在 5（CLK）而不是 3（CMD）

（本节是勘误：初版把 SCK 排在卡脚 3、GIO1 排在卡脚 5，纯属沿用了 C6 的引脚骨架，没有芯片层面的理由。）

1. **A7105 的 SCK 是纯输入**（数据手册 pin 12，`I`，3-wire SPI clock input）。S3 任意 GPIO 都能经
   GPIO matrix 做 SPI 时钟，不存在"必须用硬件 SPI 专用脚"的问题。
2. **A7105 没有复位脚**——20 个引脚里没有 RSTN，只有软件复位（`Supports software reset`）。所以卡脚 5
   在 A7105 载体上本来就是空的，让给时钟最自然。
3. 反过来，C6 的 EN、TLSR 的 RESET 都是"复位类"信号，和时钟不同族；分开落在两个卡脚上，拿万用表排查时
   也更省事（点卡脚 5 就是时钟）。

没有代价：S3 侧 A7105 本来就要另起一套 SPI 引脚宏（`FLASHER_AP_*` 那套是 UART 语义），引脚号写在宏里，
换个号只是改一行。

两个硬件细节：

- SD 卡座的 CLK 走线若带 22–33Ω 串阻（常见于 CLK 上做阻抗匹配），对几 MHz 的 SPI 时钟无影响，反而抑制过冲。
- A7105 的 SCS 没有内部上拉，**载板上给 10kΩ 到 3V3**。TF 卡座插拔瞬间信号脚会先悬空，SCS 悬空可能被
  当成有效命令。

### 6.1.2 每块载板必须加的外围

用现成模块，外围只剩三件事：**去耦、上拉、天线**。晶振和射频匹配都在模块里。

| 模块 | 去耦 | 上拉 / RC | 天线 | 备注 |
|---|---|---|---|---|
| **C6-MINI-1U** | 10µF + 0.1µF | EN：10k↑ + 1µF 到地（手册要求"不要悬空"）；**GPIO8 10k↑**（strapping，默认浮空）；GPIO9 内部弱上拉 | **-1U 没有天线**，必须外接 IPEX 座 + FPC，或板边陶瓷天线 + 净空 | UART 串 33Ω 可选 |
| **H2-MINI-1U** | 同上 | 同上；H2 的 GPIO8 默认浮空、GPIO9 默认上拉（数据手册 Table 4） | 同上 | GPIO25 是 JTAG 选择脚，别乱拉 |
| **TB-03F** | 10µF + 0.1µF | SWS 建议 10k↑；RST 10k↑（可选） | 模块板载 PCB 天线 | 24×16×3mm，天线区不能压地 |
| **A7105 模块**（MD7105-SY / XL7105-D03 一类） | 10µF + 100nF 紧贴 VDD | SCS / GIO1 / GIO2 各 10k↑ | 模块自带 | 发射瞬间电流跳变，电源走线要短要粗 |

**如果为了塞进 TF 外形改用裸片，性质就变了：**

| 裸片 | 还要自己画什么 |
|---|---|
| C6 / H2（QFN32） | 4 层板、32MHz 晶振 + 负载电容、十余颗去耦、RF 匹配 + 天线、屏蔽罩，还要外挂 Flash（除非用 FH4 内置版） |
| TLSR8250（QFN32） | 16MHz 晶振、匹配网络、天线 |
| A7105（QFN20 4×4） | 数据手册参考电路 ≈18 个电容 + 2 电阻 + 2 电感 + 16MHz 晶振 + 天线，且匹配要用网分调（论坛实测：连电容容值、焊锡量都影响） |

三件共性的事：

1. **供电**：C6 发射峰值约 0.28A、H2 约 0.2A、TLSR/A7105 都在 20mA 量级。TF 卡座单个触点通常按 0.5A 标，
   够用，但载板上要加 100µF 体电容，别指望卡座那根细触点扛瞬态。
2. **地**：卡脚 6 是唯一的地回路。载板要在触点附近铺完整地平面，天线区除外；地不连续会直接吃掉灵敏度。
3. **别带电插拔**：卡座插拔时 3V3 与信号脚是先后接触的，悬空瞬间的浪涌对 C6 的 EN/GPIO8 不友好。
   要支持热插拔就加 100µF + TVS（如 ESD9B3.3），否则断电换模块。

**机械尺寸的现实**：TF 卡是 15×11×1mm，而

| 模块 | 尺寸 |
|---|---|
| C6-MINI-1U / H2-MINI-1U | 13.2 × 16.6 × 2.4mm |
| TB-03F | 24 × 16 × 3mm |
| A7105 模块 | 约 15 × 20mm 量级 |

**没有一颗能完全装进 15×11**。所以载板只能做成"舌头 + 外挂板"：前 5mm 是插进短卡座的 8 触点舌片，
后面 16mm 左右露在卡座外面放模块——总长约 21mm，正好够 C6/H2-MINI-1U 的 16.6mm。宽度可以做到 15mm，
比舌片宽一点，靠卡座口做台阶。

### 6.1.3 C6-MINI-1U 的模块引脚号（画封装时对着这张表）

C6-MINI-1/1U 是 **53 脚 LGA**：`1~35` 是信号脚，`36~53` 全是 GND，另外 `1 / 2 / 11 / 14` 也是 GND。
载板只用到 5 个信号脚加电源地，其余留焊盘空置（strapping 脚除外）。

| 载板卡脚 | 信号 | C6 模块 pin | 模块脚名 | C6 GPIO | S3 GPIO |
|---|---|---|---|---|---|
| 1 | S3 → C6，BOOT | **23** | IO9 | GPIO9 | 47 |
| 2 | C6 → S3 | **31** | TXD0 | GPIO16（U0TXD） | 16 |
| 3 | S3 → C6 | **30** | RXD0 | GPIO17（U0RXD） | 18 |
| 4 | 供电 | **3** | 3V3 | — | 3V3 |
| 5 | 复位 | **8** | EN | EN | 17 |
| 6 | 地 | **1, 2, 11, 14, 36~53** | GND | — | GND |
| 7 | 备用 A | **24** | IO18 | GPIO18 | 15 |
| 8 | 备用 B | **25** | IO19 | GPIO19 | 48 |

**EN 没有 GPIO 号。** 它是芯片的专用使能脚（芯片 datasheet 里叫 `CHIP_PU`），不属于 GPIO 矩阵，
软件既不能读也不能写，只能用外部电平拉高/拉低。整颗 C6 上不占 GPIO 编号的脚只有 `EN`、`3V3`、`GND`、
`NC` 四类，其余全是 GPIO。所以"EN 是几号 GPIO"这个问法本身不成立——它只有焊盘号 **8**。

驱动它的是载板另一头的 S3：`FLASHER_AP_RESET = 17`，S3 拉低 2ms 以上即硬复位 C6。GPIO17 在 S3 上
是普通 IO（S3 的 strapping 只有 GPIO0/3/45/46），不会跟上电时序打架；但 S3 复位瞬间自身引脚是高阻，
C6 的 EN 靠载板上的 10k↑ + 1µF 维持高电平，这就是 6.1.2 里那条"EN 不能悬空"的实际含义。

备用选 24/25 的理由：IO18 与 IO19 是纯 GPIO（复用项只有 SDIO_CMD / SDIO_CLK，可覆盖），不落在任何
strapping 上，且位于模块外排，走线顺。IO0（pin 12）、IO1（pin 13）、IO14（pin 19）同样安全，可按布局
换用，换完同步改这张表即可。

**不能当信号用的脚**（画封装时建议在丝印上标出来）：

| pin | 脚名 | 原因 |
|---|---|---|
| 22 | IO8 | strapping：boot 模式 + ROM 串口打印，本设计固定 10k↑ |
| 20 | IO15 | strapping：JTAG 信号源选择 |
| 9 / 10 | IO4 / IO5 | MTMS / MTDI，strapping：SDIO 采样与驱动边沿 |
| 15 / 16 | IO6 / IO7 | MTCK / MTDO，JTAG |
| 17 / 18 | IO12 / IO13 | USB D- / D+ |
| 4, 7, 21, 32~35 | NC | 模块内部未引出 |
| 5, 6, 12, 13, 19, 26~29 | IO2/3、IO0/1、IO14、IO20~23 | 安全空闲脚，可作扩展，本设计未用 |

**别拿错封装**：以上是 **MINI-1 / MINI-1U** 的编号。**C6-WROOM-1 是 29 脚**（含 EPAD），同样功能的脚
号码完全不同——RXD0 在 24、TXD0 在 25、IO9 在 15、EN 在 3。封装贴错的话连 EN 都对不上，焊接前先数脚。

### 6.2 为什么 SWS 可以放在 47（BOOT 那一脚）

上游 `platformio.ini:274` 就是现成例子，注释写得很直白：

```
-D FLASHER_DEBUG_PROG=2      ; C6 的 BOOT
-D HAS_TSLR
-D FLASHER_AP_SWS=2          ; TLSR 的 SWS，同一根脚
; "only one module is ever fitted, so the pin is free for whichever it is."
```

TLSR 的 SWS 是**半双工单线**，`src2/tlsr_flasher.cpp:169` 直接拿 `Serial1` 换脚复用：

```cpp
Serial1.begin(SWS_BAUD, SERIAL_8N1, -1, config.flashPinSws);
```

所以 SWS 只要是一根普通 GPIO 就行，和 BOOT 共用完全没问题 —— 前提同样是"只插一种"。

### 6.3 固件组合（S3 侧）

只有 **两种**编法能覆盖三个 ESP/TLSR 选项：

| 编译组合 | 覆盖 | 说明 |
|---|---|---|
| `C6_OTA_FLASHING` + `FLASHER_DEBUG_SHARED` + `HAS_TSLR` + `FLASHER_AP_SWS=47` | **C6 或 TLSR** | 上游同款做法。`HAS_TSLR` 在 `espflasher.h` 的 `#elif` 链里排最后，插 C6 时身份仍是 C6、烧录照旧；TLSR 走自己的 SWS 路径 |
| `HAS_H2` + `C6_OTA_FLASHING` + `FLASHER_DEBUG_SHARED` + `HAS_TSLR` + `FLASHER_AP_SWS=47` | **H2 或 TLSR** | `HAS_H2` 必须在链里靠前，否则会去下 C6 的清单 |

C6 和 H2 **不能共用一份固件**：`flashTarget()` 里有一句硬校验

```c
if(esp_loader_get_target() != ESP_CHIP_TYPE) { wsSerial("Connected to wrong ESP32 type"); break; }
```

`ESP_CHIP_TYPE` 是编译期常量（`ESP32C6_CHIP` / `ESP32H2_CHIP`），插错芯片会直接拒绝。

两个容易漏的点：
- TLSR 烧录器在 `src2/` 下，`build_src_filter` 必须加 `+<../src2/>`，否则链接时找不到 `tlsrFlashFile`
- 只有定义了 `C6_OTA_FLASHING` 的固件才有 `checkRadio()` 的运行时检测（`#ifndef C6_OTA_FLASHING return true;`）。纯 `HAS_TSLR` 的固件在空卡槽时会认为"有射频"，卡在 `AP_STATE_OFFLINE`，`contentRunner()` 不跑，连 BLE 价签也发不出去

### 6.4 A7105 要单独说清楚

A7105 和前三个**不是一类东西**：

| | C6 / H2 / TLSR | A7105 |
|---|---|---|
| 是什么 | 会跑协议栈的协处理器 | 裸 2.4G 收发器（QFN20 4×4） |
| 谁跑 MAC / 调度 / 分块 | 模块自己 | **只能由 S3 自己跑** |
| 现有代码 | 完整固件（TLSR 是闭源二进制） | **一行都没有** |

`include/radiotransport.h` 那套 `ping/requestInfo/sendBlock` 抽象是给"协处理器"用的，
它假设对面有一个懂 OEPL 协议的智能端。A7105 没有，直接接上去等于要把
`main.c + radio.c + blockcache.c + v2link.c` 那套逻辑搬进 S3（C6 固件约上万行）。

两条现实路径：

1. **A7105 + 一颗小 MCU 做载板**，MCU 上实现 OEPL 的串口协议 + 汉硕 A7105 时序。
   好处是 S3 侧零改动（就是第 6.3 节那两份固件之一），代价是要写一份协处理器固件。
2. **S3 直驱 A7105**，在 `radiotransport.h` 之外还得自己实现射频调度和块缓存。
   工作量最大，且会和现有 `serialap.cpp` 的状态机打架。

所以四选一的现实排序是：**C6 ≈ H2 ≈ TLSR（TB-03F 现成）>> A7105**。前三个是"改配置"，第四个是"做项目"。
TLSR 甚至比 C6 更省事：固件 bin 就在仓库里、不用下载、不用管分区表，代价是 SWS 单线半双工、
且 `HAS_TSLR` 固件没有运行时射频检测（见 6.3 的坑）。

### 6.5 TLSR 的型号：8250 / 8258 / 8369 可以通刷（本节已更正）

**更正**：之前写"泰凌没有 TLSR8250、只有 8258 能跑"是错的，来自一次不可靠的检索。

- **TB-03F 模组就是 TLSR8250F512**：安信可规格书写明"基于 TLSR8250F512 芯片设计"，
  内置 **48KB SRAM + 512KB Flash**，SMD-22 封装，24×16×3mm（`wiki.diustou.com` TB-03F 页；
  世强同款订货型号标为"TB-03F_V1.1-8258"，是市场命名的混乱，芯片仍是 8250F512）。
- OEPL 自己的 4.2" AP 用的就是这颗模组，所以 **48KB SRAM 是已经量产验证过的配置**。

关键在于固件体积：`binaries/TLSR/` 里

| 文件 | 大小 |
|---|---|
| `OEPL_TLSR_AP.bin` | **20,612 B（20KB）** |
| `OEPL_TLSR_GFSK_AP.bin` | 23,412 B（23KB） |

20KB 的固件放进 512KB Flash、48KB SRAM，余量非常大。`docs/design/radio-chain-analysis.md`
里那句 "64 KB SRAM, 2–3 block buffers of 4KB" 描述的是**硬件总量**和 ESP32 侧的块缓存策略，
不是"必须 64KB 才跑得起来"。

**为什么 8250 / 8258 / 8369 能通刷同一份二进制**：都是泰凌同一代 32-bit RISC 核、同一套内存映射和
外设寄存器布局，差别只在 SRAM 容量、Flash 容量和封装选项。OEPL 的固件是照 `MCU_CORE_8258`
（`ARM_Tag_FW/OpenEPaperLink_TLSR/src/app_cfg.h:37`、`version_cfg.h` 里 `TLSR_8258_512K`）编的，
二进制里没有芯片型号的运行时校验，`flashing/config.ini` 也只是把 `TYPE 3 = 8258` 当作下载脚本的名字，
所以只要 **SRAM ≥ 实际占用、Flash ≥ bin 大小**，就能跑。你实测 8250/8258/8369 通刷可用，与这个解释一致。

| 型号 | SRAM | Flash | 结论 |
|---|---|---|---|
| **TLSR8250F512**（TB-03F） | 48KB | 512KB | ✅ 已量产验证，首选 |
| TLSR8258F512 / F1K | 64KB | 512KB / 1MB | ✅ 通刷 |
| TLSR8369 等 836x | ≥48KB | 512KB+ | ✅ 你已实测可用 |
| TLSR8253F512 | 48KB | 512KB | ✅ 容量等同 8250，理论可行 |
| TLSR8251F512 | 32KB | 512KB | ⚠️ 唯一要当心的：SRAM 少 16KB，未验证 |

所以 TLSR 这条路比之前评估的宽松得多：**不用自己编固件、不用托管固件仓库**（bin 已在仓库里，
`firmware_TLSR.json` 也是现成的），插上 TB-03F 用 SWS 一根线就能烧。唯一约束是 Flash ≥ 512KB。

## 7. 四选一的固件开源情况

四条路径的固件**全部开源、源码都在本地仓库里**（`OpenEPaperLink/ARM_Tag_FW/`、`ESP32_AP-Flasher/`），
差别在许可证、工具链和协议版本：

| 固件 | 源码位置 | 工具链 | 协议 | 许可证 |
|---|---|---|---|---|
| AP 主固件（S3） | `ESP32_AP-Flasher/` | PlatformIO / Arduino | — | 主仓库 CC BY-NC-SA 4.0 |
| C6 射频 | `ARM_Tag_FW/OpenEPaperLink_esp32_C6_AP/`（ESP-IDF）+ `Arduino_OpenEPaperLink_C6_AP/`（Arduino 版） | idf.py / Arduino CLI | **v2**（帧 + CRC16 + 序号 + 射频端块缓存） | 主仓库 CC BY-NC-SA 4.0 |
| H2 射频 | `ARM_Tag_FW/OpenEPaperLink_esp32_H2_AP/`（含 `partitions_2MB.csv`） | idf.py | v2 | 同上 |
| TLSR 射频 / 价签 | `ARM_Tag_FW/OpenEPaperLink_TLSR/`（Telink Zigbee SDK + `src/`） | make + TC32（`tc32_windows/` 已随仓库附带） | **旧协议**（3.00 release 明确 "TLSR and ZBS radios keep the old protocol"） | SDK 部分 **Apache-2.0**；OEPL 部分同主仓库 |
| A7105 | **没有固件**——OEPL 官方不支持，需要自己在 S3 侧写驱动 | — | 自定 | — |

三个对选型有实际影响的点：

1. **许可证是 CC BY-NC-SA 4.0，不是 GPL/Apache**。源码可看可改可分享（改了也要同条款分享），但**禁止商用**。
   自用、做开发板、发教程都没问题；要拿去做产品就得换方案或谈授权。TLSR 依赖的 Telink Zigbee SDK 是
   Apache-2.0，那部分可商用。
2. **C6/H2 在 3.00 起走协议 v2**：UART 传输带 CRC16 和重发、射频侧有最高 256KB 块缓存、radio 端 tag
   inventory 锁。TLSR/ZBS 保持旧协议（文本命令 + 简单和校验），功能上被冻结在"成熟可用"，吃不到这些改进。
   4" AP（TB-03F）一直跑旧协议，量产验证过，所以这不是缺陷，是"不再演进"。
3. **TLSR 没有 OTA**：固件升级只能走 SWS 两线，也就是 AP 内置的那条烧录路径（`HAS_TSLR` +
   `FLASHER_AP_SWS`）。C6/H2 支持 AP 通过 UART 对射频 OTA（`C6_OTA_FLASHING`）。

### 7.1 倾向 TLSR 的理由评估

"ESP 外围电路复杂"这个印象对**模块方案**并不完全成立——C6/H2-MINI-1U 的外围也只是去耦 + 三根上拉 +
天线，见 §6.1.2。但 TLSR 确实是四选一里外围最省的：

| 项目 | TB-03F（TLSR8250） | C6/H2-MINI-1U |
|---|---|---|
| 天线 | **板载 PCB 天线，什么都不用接** | -1U 无天线，必须外接 IPEX + FPC 或陶瓷天线 + 净空 |
| strapping | 无，上电即跑 | GPIO8 需 10k↑、EN 需 10k↑ + 1µF、GPIO9 接 BOOT 控制 |
| 供电 | ~20mA，卡座触点轻松 | 峰值 0.2~0.28A，要 100µF 体电容 |
| 载板尺寸 | 24×16×3，外挂部分放得下 | 13.2×16.6×2.4，更紧凑但天线净空难做 |

代价（§7 的 2、3 两点）：协议冻结在旧版、无 OTA。如果这台基站的定位是"稳定的价签发射器"，
这两条都不构成障碍；如果后续想玩 Thread/WiFi 或吃新协议的可靠性改进，那才轮到 C6。

结论：**只做价签基站、追求外围最简 → TLSR（TB-03F）是合理首选**，官方 4" AP 同款，bin 通刷已实测；
外围多两根上拉和一根天线不是"复杂"，是 C6 方案的全部额外成本。真要评估错的话，错的是"ESP 外围复杂"
这个说法——复杂的是裸片方案，模块方案两者只差"天线要不要外接"。

### 7.2 EN 到底连不连：Yellow AP 的做法，以及用 C6 开发板代替模块

**Yellow AP 是连的。** `platformio.ini:130` 写的是 `-D FLASHER_AP_RESET=47`——S3 的 GPIO47 直接
驱动 C6 的 EN。它不只是"复位一下"，`serialap.cpp:130-138` 的上电序列是：

```
EN 拉低 → 等 50ms → 断电 300ms → 上电 → 等 100ms → 释放 EN
```

也就是说 EN 和电源一起参与复位，保证 C6 不会在 S3 还没准备好时抢 UART。**注意 Yellow AP 的排法和
本载板契约不同**：Yellow AP 是 `47=EN / 17=TX / 18=RX`，本契约是 `47=GPIO9 / 17=EN / 18=TX / 16=RX`。
两套都能跑，因为引脚号全在宏里，但抄接线时别混。

**C6 开发板其实引出了 EN，只是丝印叫 `RST`。** ESP32-C6-DevKitC-1 的 J1 第 2 脚就是
"RST（High: 芯片使能；Low: 芯片关闭）"，也就是 CHIP_PU。找 "EN" 字样是找不到的。

如果打算拿整块 DevKitC-1 当射频模块飞线，接线是这样（按本载板契约，S3 侧脚号不变）：

| 信号 | S3 | C6-DevKitC-1 |
|---|---|---|
| 复位 | 17 | **J1-2（RST）** |
| S3 TX → C6 RX | 18 | J3-3（RX） |
| C6 TX → S3 RX | 16 | J3-2（TX） |
| BOOT | 47 | J3-11（GPIO9） |
| 地 | GND | J1-15 |

但有三个坑，都是"整块开发板"特有的，模块方案不存在：

1. **J3-2/3 上并联着板载 USB-UART 桥**。桥的 TXD 输出直接挂在 GPIO17（C6 的 RXD）上，和 S3 的
   GPIO18 形成两个输出对灌。表现是串口能收到东西但校验全错。要么拆掉桥接芯片 TXD 侧的串阻，
   要么只用另一个 USB 口（USB-Serial-JTAG，走 GPIO12/13，不占 16/17）做监视，并且**不插 UART 口那根线**。
2. **J1-1 的 3V3 是板载 LDO 的输出**，载板再给它 3V3 就是两个电源对顶（LDO 不能反灌）。所以飞线验证时
   **不要接 3V3**，让 DevKit 自己吃 USB；要由载板供电，只能从 J5 那个测电流的跳帽处断开后往模组侧注入。
3. **GPIO8 上挂着板载 RGB LED**、GPIO9 上挂着 BOOT 按钮。都不影响启动（LED 的 DIN 是高阻输入），
   但意味着"strapping 状态被板子决定了"，不能再像载板那样自己加 10k 上拉去调。

结论：**DevKitC-1 适合验证协议和固件，不适合做成载板。** 验证完就该换 C6-MINI-1U，那时候 EN 只有
模块 pin 8 一个选择，没有 RST/EN 的叫法问题。
