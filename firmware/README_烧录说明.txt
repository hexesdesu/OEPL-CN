=====================================================================
OpenEPaperLink ESP32-S2 Nano AP 固件（3.00 WebUI + NFC 版）
=====================================================================

【v2 修订：修复 ZBS243 自动刷机 "failed to connect"】
本次固件相对上一版补入了两处来自官方 Tag_Flasher（烧录器模式）的逻辑：
 1) powermgt.cpp: 去掉 powerControl() 里的 static currentState 缓存。
    原逻辑在价签已通电时会把 set_power(ZBS_ON) 直接跳过，导致进编程
    模式所需的断电-上电沿根本没产生，check_connection() 读回校验失败，
    于是每次自动刷机都报 "Sorry, failed to connect to this tag"。
 2) zbs_interface.cpp: reset() 改成"先上电（RESET 保持低）→ 等 500ms →
    再放 RESET"，与烧录器版一致；保留 leavepower=false 断电语义。
效果：现在可直接在 Web UI 上传 AP_FW_Pack.bin 后重启，AP 会自动把
      ZBS243 刷成 AP 固件，无需再切烧录器模式。
补丁原文见 zbs_flash_fix.patch（跟 master 升级后重新 git apply 即可）。

【这个固件是什么】
- 主控：ESP32-S2（LOLIN S2 Mini 或同款 4MB flash 板）
- 射频：ZBS243 价签（经串口连接，走老的串行协议）
- Web UI：3.00 同款（界面文件来自 3.00/master 的 data 目录）
- 版本号显示：3.00（编译宏 BUILD_VERSION="3.00"）
- 内容卡：QR、RSS、NFC URL、时间戳、时间数据（已开）
          日历、周视图、电价、荷兰雷达（已关，国内无用）

【文件说明】
- S2_CN_FULL_4MB.bin ......... 一次性烧录的整片镜像（推荐新手用），从 0x0 开始烧
- S2_CN_NanoAP_3.00_NFC_firmware.bin . 仅 app 固件，烧到 0x10000
- S2_CN_webui_fs.bin ......... Web UI 文件系统，烧到 0x160000（2.5MB）
- bootloader.bin ............. 烧到 0x1000
- partitions.bin ............. 分区表，烧到 0x8000（无 OTA 布局）

【烧录方法 A：整片一次性烧录】
esptool.py --chip esp32s2 write_flash 0x0 S2_CN_FULL_4MB.bin
（或用 Web Flasher：https://install.openepaperlink.de ，选自定义固件从 0x0 烧）

【烧录方法 B：分开烧（升级时只动 app，保留已上传的图片）】
esptool.py --chip esp32s2 write_flash 0x10000 S2_CN_NanoAP_3.00_NFC_firmware.bin
esptool.py --chip esp32s2 write_flash 0x160000 S2_CN_webui_fs.bin
注意：分区表已改成无 OTA 布局，首次从官方固件换过来时必须烧 partitions.bin，
      否则 app/fs 偏移对不上。换过一次以后，后续只烧 app 即可保留 spiffs 数据。

【分区布局（4MB flash，无 OTA）】
- nvs       0x9000    20 KB
- app       0x10000   1.25 MB (0x150000)
- spiffs    0x160000  2.5 MB  (0x290000) —— 上传图片空间，扣掉 Web 文件约剩 2.0 MB
- coredump  0x3F0000  64 KB

【重要提醒】
1. 这是 S2 主控 + ZBS243 价签射频的方案，引脚按 Nano AP 接法：
   SS=38 CLK=40 MOSI=39 MISO=33 RESET=37 POWER={16,17,18,21}
   TXD=35 RXD=34 TEST=36 LED=15; 裸 S2 Mini 无 WS2812（RGB_LED=-1）
   接线不同请改 platformio_env.ini 里的宏后重新编译。
2. 无 OTA：以后升级要串口烧 app。只写 0x10000 不会清掉你上传的图片。
3. NFC 生效前提：价签固件支持 NFC 且上报 CAPABILITY_HAS_NFC(0x40)，
   见同目录 README 的 NFC 验证步骤。

【ZBS243 射频固件刷新（v2 后无需再切烧录器模式）】
- AP_FW_Pack.bin 已在 Web UI 文件系统里（4 种型号，version 23）。
- 直接通过 Web UI 文件上传确保 /AP_FW_Pack.bin 存在，然后重启 AP：
  * 版本不一致 → 倒计时 30s 自动刷入
  * 死砖/未知固件 → 上传一个 AP_force_flash.bin（内容任意）→ 倒计时 10s 强制刷
- 若刷新后仍连不上，看串口 log 区分：
  * "failed to connect" → 进不了编程模式（本 v2 已修；再查供电脚 16/17/18/21 与 RESET=37 接线）
  * "Failed writing block" → SPI 接触/速度，可把 FLASHER_AP_SPEED 降到 1000000 重编
  * "Flashing done" 后连不上 → 刷完手动断电重启一次验证

【编译来源】
OpenEPaperLink master（2026-11-22）+ zbs_flash_fix.patch（见同目录）
编译配置：oapl_s2_config/platformio_env.ini 的 [env:S2_CN]
分区表：oapl_s2_config/s2_no_ota.csv
编译结果：Flash 1,298,736 / 1,376,256 字节（94.3%），RAM 18.4%
