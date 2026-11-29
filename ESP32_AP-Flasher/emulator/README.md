# 买板前的离线验证（ESP32-C5 / esp-emulator）

这个目录保存了一套**不需要真实 C5 硬件**就能验证固件的方法。核心工具是乐鑫官方的
`espressif/esp-emulator`（Rust 编写的芯片模拟器，v1.2.0）。它支持 ESP32-C5 的
CPU、2.4G Wi-Fi、NimBLE BLE 和 8MB PSRAM（5GHz 与 802.15.4 不建模，对 BLE-only AP 无影响）。

已实测：我们的 `BLE_ONLY_C5_R8` 固件能在这个模拟器里完整启动 ROM → bootloader → app，
进入 OEPL 配置 AP（`OpenEPaperLink` @ 192.168.4.1）、读 NVS/LittleFS、打印 heap 状态。
也就是说，买板前就能确认"移植后的固件确实能跑起来"。

## 一、生成模拟器可加载的合并镜像

⚠️ **关键：ESP32-C5 的 bootloader 偏移是 0x2000**（不是 0x0，也不是其它 C 系列的 0x0）。
偏移错了 ROM 会报 `invalid header`，**真机烧录同样无法启动**。

从项目根目录（`ESP32_AP-Flasher/`）执行：

```bash
# 先确保固件已编译：pio run -e BLE_ONLY_C5_R8
python -m esptool --chip esp32c5 merge-bin -o emulator/BLE_ONLY_C5_R8_merged.bin \
  0x2000  .pio/build/BLE_ONLY_C5_R8/bootloader.bin \
  0x8000  .pio/build/BLE_ONLY_C5_R8/partitions.bin \
  0xe000  <framework>/tools/partitions/boot_app0.bin \
  0x10000 .pio/build/BLE_ONLY_C5_R8/firmware.bin
```

`<framework>` 是 `~/.platformio/packages/framework-arduinoespressif32`（本机为 `C:\pio\packages\...`）。
可用 `python -m esptool --chip esp32c5 image-info emulator/BLE_ONLY_C5_R8_merged.bin` 确认
`Flash size: 16MB`。

## 二、下载模拟器组件（一次性）

```bash
cd emulator
# WASM 运行时（含 JS 胶水层，用 Node 无头加载）
curl -fsSL -o esp-emu-wasm.tar.gz \
  https://github.com/espressif/esp-emulator/releases/download/v1.2.0/esp-emu-1.2.0-wasm.tar.gz
tar -xzf esp-emu-wasm.tar.gz        # 得到 esp-emu-1.2.0-wasm/www/pkg/

# C5 rev100 ROM ELF（WASM 版不内嵌默认 ROM，必须单独提供）
curl -fsSL -o esp-rom-elfs.tar.gz \
  https://github.com/espressif/esp-rom-elfs/releases/download/20260528/esp-rom-elfs-20260528.tar.gz
tar -xzf esp-rom-elfs.tar.gz esp32c5_rev100_rom.elf
```

## 三、无头运行固件

需要 Node.js（实测 v22）。在项目里已提供 `run_c5.mjs`：

```bash
cd emulator
node run_c5.mjs                          # 默认跑 1.2 亿周期
node run_c5.mjs BLE_ONLY_C5_R8_merged.bin 20000000   # 指定镜像与周期数
```

输出就是固件的 UART 日志。成功启动应看到：

```
ESP-ROM:esp32c5-...
SPI mode:DIO, clock div:1
entry 0x4084bba0
Starting config AP, ssid: OpenEPaperLink
Working without radio.
Free heap: ...
```

### 也可以在浏览器里跑（图形界面）

打开 <https://espressif.github.io/esp-emulator/>，选 `esp32c5`，把
`BLE_ONLY_C5_R8_merged.bin` 拖进去，点 Run。固件完全在浏览器本地运行，不上传。
需要联网时，在同一页面启动官方 relay（Windows 版安装脚本见页面 Network 面板）。

## 四、PC 端纯算法测试（不需要模拟器）

`pc_tests/g5_encode_test.c` 直接编译 `src/g5/g5enc.inl`（makeimage.cpp 用的 Group5
图像编码器，无 Arduino 依赖），验证图像压缩管线：

```bash
cd emulator/pc_tests
gcc -O2 -o g5_encode_test g5_encode_test.c
./g5_encode_test
```

实测 5 种现实图案 × 5 种分辨率全部通过；高频噪声图案会 SKIP（G5 对每行颜色变化数
有固有限制，属设计约束而非缺陷）。

## 五、已知的无害启动日志

- `MSPI Timing: Failed to allocate dummy cacheline for PSRAM memory barrier!`
  —— IDF 5.5 针对 C5 rev<1.2 的 workaround，在 PSRAM 初始化前尝试分配 barrier 失败后
  跳过，PSRAM 随后正常初始化并报告 8MB。多个 C5 项目确认为预期无害。
- `TWDT already initialized`（199ms）—— Arduino core 启动阶段打印，发生在我们的
  `setup()` 之前；我们的代码用 `esp_task_wdt_reconfigure()` 正确设置 30s 超时。
- `esp_littlefs: Corrupted dir pair` / `languages.json failed` —— 模拟器是空 flash，
  首次启动没有文件系统内容所致；真机首次烧录后 OEPL 会初始化 LittleFS。

## 六、这套方法能验证什么 / 不能验证什么

**能验证**：固件能否启动、app 是否进入主流程、Wi-Fi AP 是否起来、NVS/LittleFS 路径、
heap/PSRAM 初始化、纯算法正确性、崩溃时是否有 backtrace。

**不能验证**：真实 BLE 空口收发（需要接 Bumble 虚拟控制器或真实 HCI adapter）、
5GHz Wi-Fi、802.15.4、射频共存与信号质量、真实 tag 的连接/上传时序。这些仍需真机。
