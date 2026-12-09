# OEPL radio-only AP 固件框架 (EM3581)

把 OEPL 官方 C6 射频固件的**实时层**移植到 EM3581，让十几块的二手 Zigbee 网关
（RTL8196E/MT7628 + EM3581）变成 OEPL 基站的射频前端，Linux 主机跑你自己的系统。

## 文件

- `oepl_protocol.h` — 从官方 `proto.h` 逐字节移植的帧结构、包类型、CRC 算法
- `mfglib_port.h` — **已定的 SDK 接口层**：EmberZNet 6.7.13 的 mfglib 真实原型
- `oepl_ap_fw.c` — EM3581 侧固件：rxHandler 实时应答 + UART 从属协议 + block cache

## 工具链与 SDK（已定，不用再选）

| 项目 | 版本 |
|---|---|
| IDE | Simplicity Studio **4**（EM35x 只在 SSv4 完整支持） |
| SDK | EmberZNet **6.7.13**（支持 EM35x 的最后一版） |
| 编译器 | GNU ARM **7.2.2017.q4**（SSv4 离线安装包自带） |
| 裸帧 API | **Manufacturing Library (mfglib)**，SDK 头文件 `mfglib.h` |

官方依据：docs.silabs.com/zigbee/6.6/em35x 的 "Manufacturing and Functional Test
Library" 分组 + AN1162 的 CLI/API 对照表。mfglib 的 `start` 会停掉 Zigbee 栈的
建网/入网活动，正好把整颗芯片让给 OEPL。

### AppBuilder 工程配置（照这个勾）

1. 新建 `Zigbee - SoC Empty` 工程，器件选 **EM3581**。
2. Plugins 页勾选 **Manufacturing Library**（Stack Libraries 组）——这是关键，
   不勾的话 `mfglib*` 链接不到。
3. 勾选 **Serial**（Utilities 组），把 UART 波特率设成板子上 SoC↔EM3581 的
   实际速率（VS20 是 57600bps）。
4. 把三个 `.h/.c` 加进工程；在 `emberAfMainInitCallback()` 里调 `oeplApInit()`，
   在主循环里调 `oeplApPoll()`。
5. 实现两个板级函数：`oepl_uart_put()` / `oepl_uart_get()`，直接接工程生成的
   serial 驱动即可；`hal_delayMs()` 用 HAL 的毫秒延时。
6. 编译期可选项：`-DOEPL_RX_LEN_PREFIX=0|1` 强制指定 mfglib 回调是否带长度
   前缀（默认自动识别）；`-DOEPL_STANDALONE_MAIN` 启用自带 `main()` 单独编译。

## 架构（为什么能满足 5ms）

```
价签 --802.15.4--> EM3581 rxHandler(本地闭环, 微秒级) --UART事件--> Linux host
                          |                                          |
                          <---- SET_PENDING / BLOCK_CHUNK 预推送 ------
```

- PING/ADR/XFER_COMPLETE 在 `rxHandler` 里**直接组帧发射**，不过 UART、不过队列。
  EM3581 是 24MHz Cortex-M3，解析+组帧几十微秒，5ms 窗口绰绰有余。
- BLOCK_REQUEST 先回 ACK，再 burst 发 42 个 part；期间 tag 在睡，无实时约束。
- 图像数据由 host 在 tag 请求**之前**用 `CMD_BLOCK_CHUNK` 推到片内 4KB cache，
  请求到来时直接从 RAM 发，避开 Linux 的尾延迟。

## 协议保真度

以下均来自官方 C6 源码，不是猜测：

- AP→tag 头 = **21 字节**：FCF `41 CC` + seq + PAN + dst[8] + src[8]；
  type 在 `radiotxbuffer[22]`（[0] 是长度字节）
- tag→AP 头 = **17 字节**：FCF 低字节 `0x41`（dst 16-bit / src 64-bit /
  无 PAN 压缩）+ seq + dstPan + dstAddr[2] + srcPan + src[8]；
  type 在 header 之后第 17 字节，payload 从第 18 字节起
- 所有发送帧 payload 后带 **2 字节 padding**（`RAW_PKT_PADDING=2`），计入长度
- PAN ID = `0x4447`，默认信道 25
- CRC = `addCRC()`：payload 从第 1 字节累加到末尾，低 8 位写入第 0 字节；
  校验范围不含 MAC header、不含包类型字节
- 包类型字节位于 MAC header 之后第一个字节，payload 紧随其后
- 时序阈值：PING/ADR/XFC >5ms 跳过，BLOCK_REQUEST >7ms 跳过
- PONG 用 `srcPan`，AVAIL_DATA_INFO 用 `dstPan`（源码里就是这样，别改）
- 无数据回 `dataType = DATATYPE_NOUPDATE(0)`

## 落地前还剩两件事

1. **烧录**（硬件坑，不是代码问题）：fakuivan 项目已验证——EM3581 bootloader
   （v5.7.4.0）走 UART XMODEM，115200bps。但 RX(PB2) 在 bootloader 模式下浮空、
   PCB 缺上拉电阻，**必须拆开接芯片顶部的测试点，外部 UART 的 TX 加约 10kΩ
   上拉**，否则刷不进去。有 SWD 口的话直接 SWD 更省事。

2. **真机编译验证**：这个环境没有 Simplicity Studio / EmberZNet SDK，我没有编译
   过，所以准确说法是**协议按官方源码逐字节核对、SDK 接口按官方文档定版、
   但未在真机编译运行**。第一版建议先只跑 `mfglibStart()` + 打印收到的帧，
   确认回调格式（长度前缀开/关）和帧偏移对上，再打开实时应答。

## UART 从属协议（host <-> EM3581）

帧格式：`AA CMD LEN PAYLOAD... SUM`，SUM = 前面所有字节之和（8 位回绕）

| CMD | 方向 | 含义 |
|---|---|---|
| 0x01 SET_PENDING | host→radio | mac[8] + AvailDataInfo[17]，登记待发数据 |
| 0x02 SET_CHANNEL | host→radio | 信道号 |
| 0x03 BLOCK_CHUNK | host→radio | offset[3] + len[1] + data，预推图像分片 |
| 0x04 BLOCK_COMMIT | host→radio | ver[8] + blockId[1] + validLen[2] |
| 0x05 GET_STATUS | host→radio | 查询状态 |
| 0x81 EVT_CHECKIN | radio→host | mac[8] + AvailDataReq[21] |
| 0x82 EVT_XFER_COMPLETE | radio→host | mac[8] |
| 0x83 EVT_STATUS | radio→host | channel/power/seq/pendingSlots |

## 下一步

你在 Linux 侧只需实现：收到 `EVT_CHECKIN` 决定推什么图 → `BLOCK_CHUNK` +
`BLOCK_COMMIT` + `SET_PENDING` 下发。这部分我也可以一起写。
