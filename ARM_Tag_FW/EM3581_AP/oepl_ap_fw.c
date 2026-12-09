/*
 * OEPL radio-only AP firmware for Silicon Labs EM3581
 * ============================================================================
 * 设计: 把 C6 radio 固件的实时部分搬到 EM3581, 用 mfglib 裸帧 API 直接收发
 *       802.15.4 帧。所有 5ms 硬实时应答(PING/ADR/XFC/BLOCK_REQ)在 EM3581
 *       本地闭环完成; 图像数据由 host(Linux) 经 UART 预推送到片内 block cache。
 *
 * 为什么这样能过 5ms: rxHandler 里解析+组帧+发射全是内存操作, 24MHz M3 上
 *       几十微秒级, 不经过 UART / 不经过 host / 不经过任务队列。
 *
 * 目标工具链 (已定, 见 README):
 *   Simplicity Studio 4 + EmberZNet SDK 6.7.13 + GNU ARM 7.2.1
 *   这是支持 EM35x 的最后一版 SDK。裸帧接口 = mfglib (Manufacturing Library),
 *   真实签名集中在 mfglib_port.h, 不是占位层。
 *
 * 需要按板子填的只有两处:
 *   - oepl_uart_put/get  -> 接 AppBuilder 生成的 serial 驱动
 *   - hal_delayMs        -> 接 HAL 的毫秒延时
 * ============================================================================
 */
#include "oepl_protocol.h"
#include "mfglib_port.h"
#include <string.h>

/* ------------------------------------------------------------------ */
/* 硬件抽象 - 按板子/工程替换这两个函数                                  */
/* ------------------------------------------------------------------ */
extern void  oepl_uart_put(uint8_t c);
extern bool  oepl_uart_get(uint8_t *c);
extern void  hal_delayMs(uint32_t ms);

/* ------------------------------------------------------------------ */
/* 配置                                                                */
/* ------------------------------------------------------------------ */
#define MY_MAC_LEN        8
#define MAX_PENDING_MACS  8
#define BLOCK_CACHE_SIZE  (BLOCK_DATA_SIZE + 16)

/* 本 AP 的 64-bit MAC (实际工程从 token / 数据库读入) */
static uint8_t  gMyMac[MY_MAC_LEN] = { 0x00, 0x02, 0x1E, 0xDA, 0xAE, 0x3B, 0x17, 0x01 };
static uint8_t  gChannel = OEPL_DEFAULT_CHANNEL;
static uint8_t  gTxPower = 10;
static uint8_t  gSeq = 0;

/* 前置声明: 事件上报在 UART 段定义, 但被下面的实时包处理函数调用 */
void reportCheckin(const uint8_t *mac, const OEPL_AvailDataReq *adr);
void reportXferComplete(const uint8_t *mac);
static void sendBlockBurst(const uint8_t *dstMac,
                           const OEPL_BlockRequest *req,
                           uint16_t waitMs);

/* ------------------------------------------------------------------ */
/* 数据结构                                                            */
/* ------------------------------------------------------------------ */
typedef struct {
    uint8_t           active;
    uint8_t           mac[8];
    OEPL_AvailDataInfo info;      /* 含 checksum, 17B */
    uint16_t          attemptsLeft;
} PendingSlot;

static PendingSlot gPending[MAX_PENDING_MACS];

/* 片内 block cache: host 预推送, tag 请求时直接从 RAM 发, 不走 UART */
static uint8_t  gBlockCache[BLOCK_CACHE_SIZE];
static uint32_t gBlockValid = 0;
static uint64_t gBlockVer   = 0;
static uint8_t  gBlockId    = 0;

/* ------------------------------------------------------------------ */
/* CRC8 - 与 C6 源码 addCRC/checkCRC 完全一致                           */
/* ------------------------------------------------------------------ */
static void addCRC(void *p, uint8_t len)
{
    uint8_t total = 0;
    for (uint8_t c = 1; c < len; c++) {
        total += ((uint8_t *)p)[c];
    }
    ((uint8_t *)p)[0] = total;
}

static bool checkCRC(void *p, uint8_t len)
{
    uint8_t total = 0;
    for (uint8_t c = 1; c < len; c++) {
        total += ((uint8_t *)p)[c];
    }
    return ((uint8_t *)p)[0] == total;
}

/* ------------------------------------------------------------------ */
/* 组帧工具 - radiotxbuffer[0] 是长度字节, 帧从 [1] 开始                  */
/* ------------------------------------------------------------------ */
static uint8_t gTxBuf[RADIO_MAX_PACKET_LEN + 4];

typedef struct {
    OEPL_MacFrameNormal hdr;      /* 21B */
    uint8_t             type;     /* 包类型, 紧跟 MAC header */
    uint8_t             payload[];/* payload[0] = checksum */
} __attribute__((packed)) OEPL_TxFrame;

static OEPL_TxFrame *beginFrame(uint8_t payloadLen)
{
    OEPL_TxFrame *f = (OEPL_TxFrame *)(gTxBuf + 1);
    memset(gTxBuf, 0, sizeof(OEPL_MacFrameNormal) + 2 + payloadLen + RAW_PKT_PADDING);
    f->hdr.fcs.frameType       = 1;   /* data */
    f->hdr.fcs.panIdCompressed = 1;
    f->hdr.fcs.destAddrType    = 3;   /* 64-bit */
    f->hdr.fcs.srcAddrType     = 3;   /* 64-bit */
    f->hdr.seq                 = gSeq++;
    f->hdr.pan                 = PROTO_PAN_ID;
    memcpy(f->hdr.src, gMyMac, MY_MAC_LEN);
    return f;
}

static void finishAndSend(OEPL_TxFrame *f, uint8_t payloadLen)
{
    /* 长度 = MAC header(21) + type(1) + payload + padding(2) */
    gTxBuf[0] = (uint8_t)(sizeof(OEPL_MacFrameNormal) + 1 + payloadLen + RAW_PKT_PADDING);
    mfglibSendPacket(gTxBuf, gTxBuf[0]);
}

/* ------------------------------------------------------------------ */
/* 包处理 - 全部在 rxHandler 内同步调用, 保证 5ms 窗口                    */
/* ------------------------------------------------------------------ */

/* PING -> PONG (窗口 5ms): 回当前信道, 无 CRC payload */
static void handlePing(const uint8_t *srcMac, uint16_t srcPan)
{
    OEPL_TxFrame *f = beginFrame(1);
    memcpy(f->hdr.dst, srcMac, 8);
    f->hdr.pan  = srcPan;            /* 源码: PONG 用 srcPan */
    f->type     = PKT_PONG;
    f->payload[0] = gChannel;        /* PONG 的 payload 就是信道字节 */
    finishAndSend(f, 1);
}

/* ADR / SHORTREQ -> AVAIL_DATA_INFO (窗口 5ms) */
static void handleAdr(const OEPL_MacFrameBcast *rx,
                      const OEPL_AvailDataReq *adr,
                      bool checkAdrCrc)
{
    if (checkAdrCrc && !checkCRC((void *)adr, sizeof(OEPL_AvailDataReq))) {
        return;
    }

    OEPL_TxFrame *f = beginFrame(sizeof(OEPL_AvailDataInfo));
    memcpy(f->hdr.dst, rx->src, 8);
    f->hdr.pan  = rx->dstPan;        /* 源码: INFO 用 dstPan */
    f->type     = PKT_AVAIL_DATA_INFO;

    OEPL_AvailDataInfo *info = (OEPL_AvailDataInfo *)f->payload;
    bool haveData = false;
    for (uint8_t c = 0; c < MAX_PENDING_MACS; c++) {
        if (gPending[c].active && gPending[c].attemptsLeft &&
            memcmp(gPending[c].mac, rx->src, 8) == 0) {
            memcpy(info, &gPending[c].info, sizeof(OEPL_AvailDataInfo));
            haveData = true;
            break;
        }
    }
    if (!haveData) {
        info->dataType = DATATYPE_NOUPDATE;
    }
    addCRC(info, sizeof(OEPL_AvailDataInfo));
    finishAndSend(f, sizeof(OEPL_AvailDataInfo));

    /* 上报 host: checkin (非实时, 串口慢慢发) */
    reportCheckin(rx->src, adr);
}

/* BLOCK_REQUEST -> ACK (窗口 7ms), 然后 burst 发 block part */
static void handleBlockRequest(const OEPL_MacFrameBcast *rx,
                               const OEPL_BlockRequest *req)
{
    if (!checkCRC((void *)req, sizeof(OEPL_BlockRequest))) {
        return;
    }
    /* 只服务 cache 里持有的版本 */
    if (req->ver != gBlockVer) {
        return;
    }

    uint16_t waitMs = 15;  /* PLEASE_WAIT_CACHED_MS: 数据已在 RAM */
    OEPL_TxFrame *f = beginFrame(sizeof(OEPL_BlockRequestAck));
    memcpy(f->hdr.dst, rx->src, 8);
    f->hdr.pan  = rx->dstPan;
    f->type     = PKT_BLOCK_REQUEST_ACK;
    OEPL_BlockRequestAck *ack = (OEPL_BlockRequestAck *)f->payload;
    ack->pleaseWaitMs = waitMs;
    addCRC(ack, sizeof(OEPL_BlockRequestAck));
    finishAndSend(f, sizeof(OEPL_BlockRequestAck));

    /* 延时后 burst 发送 42 个 part (tag 在这段时间睡, 无实时约束) */
    hal_delayMs(waitMs + 5);
    sendBlockBurst(rx->src, req, waitMs);
}

static void sendBlockBurst(const uint8_t *dstMac,
                           const OEPL_BlockRequest *req,
                           uint16_t waitMs)
{
    (void)waitMs;
    uint32_t base = (uint32_t)req->blockId * BLOCK_DATA_SIZE;
    uint32_t remaining = gBlockValid > base ? gBlockValid - base : 0;
    if (remaining > BLOCK_DATA_SIZE) remaining = BLOCK_DATA_SIZE;
    uint8_t parts = (uint8_t)((remaining + BLOCK_PART_DATA_SIZE - 1) / BLOCK_PART_DATA_SIZE);

    for (uint8_t p = 0; p < parts; p++) {
        uint32_t off = (uint32_t)p * BLOCK_PART_DATA_SIZE;
        uint8_t n = BLOCK_PART_DATA_SIZE;
        if (off + n > remaining) n = (uint8_t)(remaining - off);

        OEPL_TxFrame *f = beginFrame(sizeof(OEPL_BlockPart));
        memcpy(f->hdr.dst, dstMac, 8);
        f->type = PKT_BLOCK_PART;
        OEPL_BlockPart *bp = (OEPL_BlockPart *)f->payload;
        bp->blockId   = req->blockId;
        bp->blockPart = p;
        memcpy(bp->data, gBlockCache + base + off, n);
        memset(bp->data + n, 0, BLOCK_PART_DATA_SIZE - n);
        addCRC(bp, sizeof(OEPL_BlockPart));
        finishAndSend(f, sizeof(OEPL_BlockPart));
    }
}

/* XFER_COMPLETE -> ACK (窗口 5ms) */
static void handleXferComplete(const OEPL_MacFrameBcast *rx, uint8_t *payload, uint8_t len)
{
    (void)len;
    (void)payload;
    /* 官方: XFER_COMPLETE_ACK 只有 type 字节, 长度 = 21+1+0+2 = 24 */
    OEPL_TxFrame *f = beginFrame(0);
    memcpy(f->hdr.dst, rx->src, 8);
    f->hdr.pan  = rx->dstPan;
    f->type     = PKT_XFER_COMPLETE_ACK;
    finishAndSend(f, 0);

    for (uint8_t c = 0; c < MAX_PENDING_MACS; c++) {
        if (gPending[c].active && memcmp(gPending[c].mac, rx->src, 8) == 0) {
            gPending[c].active = 0;
            break;
        }
    }
    reportXferComplete(rx->src);
}

/* ------------------------------------------------------------------ */
/* RX 回调 - 实时路径入口                                                */
/* 签名是 mfglib 6.x 的真实原型: (packet, linkQuality, rssi)             */
/* ------------------------------------------------------------------ */
static void rxHandler(uint8_t *packet, uint8_t linkQuality, int8_t rssi)
{
    (void)linkQuality;
    (void)rssi;

    /* mfglib 各版本对 packet[0] 的约定不完全一致: 有的带 1 字节长度前缀,
     * 有的直接给 PSDU。用 FCF = 41 88 / 41 CC 自动识别, 也可在编译期用
     * -DOEPL_RX_LEN_PREFIX=0 或 1 强制指定。 */
    uint8_t *frame;
    uint8_t  len;
#if defined(OEPL_RX_LEN_PREFIX)
    len   = packet[0];
    frame = packet + 1;
#else
    if (packet[0] != OEPL_FCF_LO && packet[1] == OEPL_FCF_LO &&
        (packet[2] == 0x88 || packet[2] == 0xCC)) {
        len   = packet[0];      /* 有长度前缀 */
        frame = packet + 1;
    } else {
        len   = RADIO_MAX_PACKET_LEN;
        frame = packet;         /* 无长度前缀 */
    }
#endif

    if (len < (uint8_t)sizeof(OEPL_MacFrameBcast) + 1) return;

    const OEPL_MacFrameBcast *rx = (const OEPL_MacFrameBcast *)frame;

    /* 只处理 tag->AP 的 broadcast 头: data / dst 16-bit / src 64-bit /
     * 无 PAN 压缩。这跟官方 getPacketType() 的判定条件逐项一致。 */
    if (rx->fcs.frameType != 1 || rx->fcs.destAddrType != 2 ||
        rx->fcs.srcAddrType != 3 || rx->fcs.panIdCompressed != 0) return;

    /* PAN 过滤: 只认 OEPL 的 PAN */
    if (rx->srcPan != PROTO_PAN_ID && rx->dstPan != PROTO_PAN_ID) return;

    /* type 在 17 字节头之后, payload 再后 1 字节 (官方源码偏移) */
    uint8_t type = frame[sizeof(OEPL_MacFrameBcast)];
    uint8_t *payload = frame + sizeof(OEPL_MacFrameBcast) + 1;
    uint8_t payloadLen = len - (uint8_t)sizeof(OEPL_MacFrameBcast) - 1;

    switch (type) {
    case PKT_PING:
        handlePing(rx->src, rx->srcPan);
        break;

    case PKT_AVAIL_DATA_REQ:
        if (payloadLen >= sizeof(OEPL_AvailDataReq))
            handleAdr(rx, (const OEPL_AvailDataReq *)payload, true);
        break;

    case PKT_AVAIL_DATA_SHORTREQ: {
        /* 官方源码: SHORTREQ 整帧只有 17B 头 + 1B type (ret==18), 没有 payload;
         * 剩下的 ADR 结构体由 AP 补零, 再按 V2_CHECKIN_SHORT 处理。 */
        OEPL_AvailDataReq adr;
        memset(&adr, 0, sizeof(adr));
        if (payloadLen) {
            uint8_t n = payloadLen < sizeof(adr) ? (uint8_t)sizeof(adr) : payloadLen;
            memcpy(&adr, payload, n);
        }
        handleAdr(rx, &adr, false);   /* short 包 CRC 规则不同, 不做校验 */
        break;
    }

    case PKT_BLOCK_REQUEST:
    case PKT_BLOCK_PARTIAL_REQUEST:
        if (payloadLen >= sizeof(OEPL_BlockRequest))
            handleBlockRequest(rx, (const OEPL_BlockRequest *)payload);
        break;

    case PKT_XFER_COMPLETE:
        handleXferComplete(rx, payload, payloadLen);
        break;

    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* UART 协议 (radio <-> Linux host)                                     */
/* 帧: [SOF 0xAA][CMD][LEN][PAYLOAD...][SUM] ; SUM = 前面所有字节之和     */
/* ------------------------------------------------------------------ */
#define UART_SOF      0xAA
#define CMD_SET_PENDING  0x01
#define CMD_SET_CHANNEL  0x02
#define CMD_BLOCK_CHUNK  0x03
#define CMD_BLOCK_COMMIT 0x04
#define CMD_GET_STATUS   0x05

#define EVT_CHECKIN       0x81
#define EVT_XFER_COMPLETE 0x82
#define EVT_STATUS        0x83

static void uartSend(uint8_t cmd, const uint8_t *data, uint8_t len)
{
    uint8_t sum = UART_SOF + cmd + len;
    oepl_uart_put(UART_SOF);
    oepl_uart_put(cmd);
    oepl_uart_put(len);
    for (uint8_t i = 0; i < len; i++) {
        oepl_uart_put(data[i]);
        sum += data[i];
    }
    oepl_uart_put(sum);
}

void reportCheckin(const uint8_t *mac, const OEPL_AvailDataReq *adr)
{
    uint8_t buf[8 + sizeof(OEPL_AvailDataReq)];
    memcpy(buf, mac, 8);
    memcpy(buf + 8, adr, sizeof(OEPL_AvailDataReq));
    uartSend(EVT_CHECKIN, buf, sizeof(buf));
}

void reportXferComplete(const uint8_t *mac)
{
    uartSend(EVT_XFER_COMPLETE, mac, 8);
}

static void processUart(uint8_t cmd, const uint8_t *data, uint8_t len)
{
    switch (cmd) {
    case CMD_SET_PENDING: {
        if (len < 8 + sizeof(OEPL_AvailDataInfo)) break;
        for (uint8_t c = 0; c < MAX_PENDING_MACS; c++) {
            if (!gPending[c].active) {
                gPending[c].active = 1;
                memcpy(gPending[c].mac, data, 8);
                memcpy(&gPending[c].info, data + 8, sizeof(OEPL_AvailDataInfo));
                gPending[c].attemptsLeft = gPending[c].info.nextCheckIn;
                break;
            }
        }
        break;
    }
    case CMD_SET_CHANNEL:
        if (len >= 1) {
            gChannel = data[0] <= 27 ? data[0] : OEPL_DEFAULT_CHANNEL;
            mfglibSetChannel(gChannel);
        }
        break;
    case CMD_BLOCK_CHUNK:
        if (len >= 4) {
            uint32_t off = (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
                           ((uint32_t)data[2] << 16);
            uint8_t n = data[3];
            if (off + n <= BLOCK_CACHE_SIZE && len >= 4 + n)
                memcpy(gBlockCache + off, data + 4, n);
        }
        break;
    case CMD_BLOCK_COMMIT:
        /* payload: ver[8] + blockId[1] + validLen[2] = 11 字节 */
        if (len >= 11) {
            gBlockVer = 0;
            for (uint8_t i = 0; i < 8; i++)
                gBlockVer |= ((uint64_t)data[i]) << (8 * i);
            gBlockId = data[8];
            gBlockValid = (uint32_t)data[9] | ((uint32_t)data[10] << 8);
            if (gBlockValid > BLOCK_CACHE_SIZE) gBlockValid = BLOCK_CACHE_SIZE;
        }
        break;
    case CMD_GET_STATUS: {
        uint8_t st[4] = { gChannel, gTxPower, gSeq, MAX_PENDING_MACS };
        uartSend(EVT_STATUS, st, sizeof(st));
        break;
    }
    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* 入口: 给 AppBuilder 工程用 (无 main, 避免和生成代码冲突)              */
/*   - emberAfMainInitCallback() 里调 oeplApInit()                     */
/*   - 主循环 / emberAfMainTickCallback() 里调 oeplApPoll()             */
/* 想单独编译运行时加 -DOEPL_STANDALONE_MAIN 启用自带 main()。          */
/* ------------------------------------------------------------------ */
static uint8_t gUartFrame[140];
static uint8_t gUartIdx = 0;
static bool    gUartInFrame = false;

void oeplApInit(void)
{
    /* mfglib 提供裸 802.15.4 PSDU 收发; start 会停掉 Zigbee 栈的网络活动 */
    mfglibSetChannel(gChannel);
    mfglibSetPower(0, (int8_t)gTxPower);  /* (txPowerMode, power), EM35x 忽略 mode */
    mfglibStart(rxHandler);

    memset(gPending, 0, sizeof(gPending));
    memset(gBlockCache, 0, sizeof(gBlockCache));
}

void oeplApPoll(void)
{
    uint8_t c;
    while (oepl_uart_get(&c)) {
        if (!gUartInFrame) {
            if (c == UART_SOF) { gUartFrame[gUartIdx++] = c; gUartInFrame = true; }
            continue;
        }
        gUartFrame[gUartIdx++] = c;
        /* 完整帧: SOF(1)+CMD(1)+LEN(1)+PAYLOAD(len)+SUM(1) = len + 4 */
        if (gUartIdx >= 4 && gUartIdx == (uint8_t)(gUartFrame[2] + 4)) {
            uint8_t sum = 0;
            for (uint8_t i = 0; i < gUartIdx - 1; i++) sum += gUartFrame[i];
            if (sum == gUartFrame[gUartIdx - 1])
                processUart(gUartFrame[1], gUartFrame + 3, gUartFrame[2]);
            gUartIdx = 0;
            gUartInFrame = false;
        }
        if (gUartIdx >= sizeof(gUartFrame)) { gUartIdx = 0; gUartInFrame = false; }
    }
    /* 射频由 mfglib 中断驱动, 这里只处理非实时 UART */
}

#if defined(OEPL_STANDALONE_MAIN)
int main(void)
{
    oeplApInit();
    for (;;) oeplApPoll();
}
#endif
