# Pocket Dongle S3 0.96" 板级参考资料

开发板卖家随板提供的 demo 资料，归档在这里作为 ESP32-S3 移植的辅助研究材料。
**不是 OEPL 固件的一部分，不参与编译**，只用于对照引脚、面板初始化参数和厂商默认行为。

与 `docs/pocket-dongle-s3-096-c6.zh-CN.md`（移植说明）配套阅读：那份文档里的接线结论、
ST7735S 80×160 参数、TF 卡座复用为射频口等，都是拿这里的 demo 实测/比对出来的。

## 目录

```
demo/
├─ Arduino/
│  ├─ examples/250428/          Arduino IDE 例程（厂商原样，已剔除 build 产物）
│  │  ├─ GIF/                   GIF 播放
│  │  ├─ GPIO_Test/             15 路 IO 引脚遍历
│  │  ├─ SD-card-image/         TF 卡读图
│  │  ├─ WIFIAP/                开 AP
│  │  └─ WIFISTA/               连路由器
│  └─ config/                   板级配置头（从厂商库中抽出，见下）
├─ ESP-IDF/
│  └─ usb_msc_wireless_disk/    ESP-IDF 工程：USB 无线 U 盘（源码，已剔除 build/ 与 managed_components/）
├─ firmware/                    厂商烧录好的 5 套样例固件（target.bin）
├─ datasheets/                  0.96" LCD 规格书、ESP32-S3 中文数据手册
└─ driver/                      USB 驱动
```

## 版本

| 组件 | 版本 |
|---|---|
| LVGL | 8.3.7 |
| TFT_eSPI | 2.5.0 |
| ESP-IDF 工程 | 见 `demo/ESP-IDF/usb_msc_wireless_disk/dependencies.lock` |

`demo/Arduino/config/` 里放的是**板级相关**的三个头文件：

- `User_Setup.h` —— ST7735S 80×160 的引脚与驱动宏（本板 TF 卡座已改作射频口，屏幕走 GPIO10..14）
- `User_Setup_Select.h`
- `lv_conf.h`

把它们拷回 `libraries/TFT_eSPI/` 和 `libraries/lvgl/` 即可复现厂商例程的编译环境。

## 未收录的内容及原因

| 内容 | 原大小 | 原因 |
|---|---|---|
| `Pocket-Dongle-S3-0.96-demo.zip` | 148.8 MB | 超过 GitHub 单文件 100 MB 硬限制；且是厂商整体打包件，与下面已拆开的目录内容重复 |
| `lib/lvgl` | 157.3 MB | 上游库，非本板专用；只保留 `lv_conf.h` |
| `lib/TFT_eSPI` | 41.2 MB | 同上；只保留 `User_Setup*.h` |
| `lib/JPEGDecoder`、`lib/ESP32-BLE-Mouse-master` | 1.1 + 0.02 MB | 上游库，Arduino 库管理器可直接装 |
| `examples/**/build/`、`ESP-IDF/**/build/` | 约 133 + 90 MB | 编译产物（`.elf`/`.map`/`.bin`），可重新编译 |
| `ESP-IDF/**/managed_components/` | 12.7 MB | 组件管理器按 `dependencies.lock` 自动拉取 |

需要完整原始包时找卖家索取 `Pocket-Dongle-S3-0.96-demo.zip`。

## 脱敏说明

`WIFISTA` 例程的注释里原本带有打包者的真实 WiFi SSID 和密码，归档前已删除，
只保留 `12345678` 占位符。其余文件为厂商原始内容，未作改动。
