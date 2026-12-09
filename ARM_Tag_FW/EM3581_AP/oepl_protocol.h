/*
 * OEPL (Open EPaper Link) 空口协议定义 - EM3581 移植用
 *
 * 来源: OpenEPaperLink/ARM_Tag_FW/OpenEPaperLink_esp32_C6_AP/main/proto.h
 * 用途: 在 EM3581 上重建 OEPL 射频前端 (radio-only AP)
 *
 * 注意: 这是协议常量和结构体的逐字节移植。EM3581 侧只需实现
 * PING/ADR/BLOCK 这几类实时应答, host (Linux) 负责数据和事件。
 */
#ifndef OEPL_PROTOCOL_H
#define OEPL_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>

/* ---- 802.15.4 层常量 ---- */
#define PROTO_PAN_ID            (0x4447)   /* OEPL 2.4GHz PAN */
#define PROTO_PAN_ID_SUBGHZ     (0x1337)   /* 本方案不用 */
#define OEPL_DEFAULT_CHANNEL    25
#define RADIO_MAX_PACKET_LEN    125
#define RAW_PKT_PADDING         2

/* ---- 802.15.4 帧控制字段 (FCF), little-endian ---- */
typedef struct {
    uint8_t frameType       : 3;   /* 1 = data */
    uint8_t secure          : 1;
    uint8_t framePending    : 1;
    uint8_t ackReqd         : 1;
    uint8_t panIdCompressed : 1;
    uint8_t rfu1            : 1;
    uint8_t rfu2            : 2;
    uint8_t destAddrType    : 2;   /* 3 = 64-bit extended */
    uint8_t frameVer        : 2;
    uint8_t srcAddrType     : 2;   /* 3 = 64-bit extended */
} __attribute__((packed)) OEPL_MacFcs;

/* tag -> AP: 广播寻址帧头 (PING / ADR / XFC 用) */
typedef struct {
    OEPL_MacFcs fcs;
    uint8_t     seq;
    uint16_t    dstPan;
    uint16_t    dstAddr;
    uint16_t    srcPan;
    uint8_t     src[8];
} __attribute__((packed)) OEPL_MacFrameBcast;

/* AP -> tag: normal 帧头 (PONG / INFO / BLOCK_PART 用) */
typedef struct {
    OEPL_MacFcs fcs;
    uint8_t     seq;
    uint16_t    pan;
    uint8_t     dst[8];
    uint8_t     src[8];
} __attribute__((packed)) OEPL_MacFrameNormal;

/* 标准 FCF 值: 0x41 0xCC (data, PAN压缩, 64-bit dst/src) */
#define OEPL_FCF_LO  0x41
#define OEPL_FCF_HI  0xCC

/* ---- OEPL 包类型 (MAC header 之后第一个字节) ---- */
#define PKT_TAG_RETURN_DATA          0xE1
#define PKT_TAG_RETURN_DATA_ACK      0xE2
#define PKT_AVAIL_DATA_SHORTREQ      0xE3
#define PKT_BLOCK_REQUEST            0xE4
#define PKT_AVAIL_DATA_REQ           0xE5
#define PKT_AVAIL_DATA_INFO          0xE6
#define PKT_BLOCK_PARTIAL_REQUEST    0xE7
#define PKT_BLOCK_PART               0xE8
#define PKT_BLOCK_REQUEST_ACK        0xE9
#define PKT_XFER_COMPLETE            0xEA
#define PKT_XFER_COMPLETE_ACK        0xEB
#define PKT_CANCEL_XFER              0xEC
#define PKT_PING                     0xED
#define PKT_PONG                     0xEE

/* ---- 时序阈值 (从 C6 源码 tooLateToAnswer() 抄来) ---- */
#define REPLY_DEADLINE_US_FAST  5000UL   /* PING / ADR / XFC */
#define REPLY_DEADLINE_US_BLOCK 7000UL   /* BLOCK_REQUEST */

/* ---- payload 结构 ----
 * 重要: 每个 payload 结构的第 0 字节是 checksum, 由 addCRC() 填入。
 * 校验算法: sum(p[1..len-1]) 低 8 位, 存到 p[0]。不含 MAC header, 不含包类型字节。
 */
typedef struct {
    uint8_t  checksum;
    uint8_t  lastPacketLQI;
    int8_t   lastPacketRSSI;
    int8_t   temperature;
    uint16_t batteryMv;
    uint8_t  hwType;
    uint8_t  wakeupReason;
    uint8_t  capabilities;
    uint16_t tagSoftwareVersion;
    uint8_t  currentChannel;
    uint8_t  customMode;
    uint8_t  reserved[8];
} __attribute__((packed)) OEPL_AvailDataReq;   /* sizeof = 21 (官方 proto.h) */

typedef struct {
    uint8_t  checksum;
    uint64_t dataVer;
    uint32_t dataSize;
    uint8_t  dataType;
    uint8_t  dataTypeArgument;
    uint16_t nextCheckIn;
} __attribute__((packed)) OEPL_AvailDataInfo;  /* sizeof = 17 (官方 proto.h) */

typedef struct {
    uint8_t  checksum;
    uint64_t ver;
    uint8_t  blockId;
    uint8_t  type;
    uint8_t  requestedParts[6];
} __attribute__((packed)) OEPL_BlockRequest;

typedef struct {
    uint8_t  checksum;
    uint16_t pleaseWaitMs;
} __attribute__((packed)) OEPL_BlockRequestAck;

typedef struct {
    uint8_t  checksum;
    uint8_t  blockId;
    uint8_t  blockPart;
    uint8_t  data[99];
} __attribute__((packed)) OEPL_BlockPart;

#define BLOCK_PART_DATA_SIZE   99
#define BLOCK_MAX_PARTS        42
#define BLOCK_DATA_SIZE        4096UL
#define DATATYPE_NOUPDATE      0

#endif /* OEPL_PROTOCOL_H */
