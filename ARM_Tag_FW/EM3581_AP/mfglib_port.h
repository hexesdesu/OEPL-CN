/*
 * mfglib_port.h - Silicon Labs Manufacturing Library 裸 802.15.4 接口
 * ============================================================================
 * 目标 SDK : EmberZNet 6.7.13 (Simplicity Studio 4, GNU ARM 7.2.2017.q4)
 *            这是支持 EM35x / EM3581 的最后一版 SDK。
 *
 * 接口依据 : docs.silabs.com/zigbee/6.6/em35x
 *            "Manufacturing and Functional Test Library" 分组
 *            + Silicon Labs 工程师在社区给出的 mfglib.h 原型
 *            + AN1162 (Manufacturing Library CLI <-> API 对照表)
 *
 * 策略: 工程里能找到 SDK 自带的 mfglib.h 就直接用它 (最权威);
 *       找不到才用下面按上述来源核对的声明。这样不会因为 SDK 小版本
 *       差异导致重复定义或签名冲突。
 * ============================================================================
 */
#ifndef OEPL_MFGLIB_PORT_H
#define OEPL_MFGLIB_PORT_H

#include <stdint.h>

#if defined(__has_include)
#  if __has_include("mfglib.h")
#    include "mfglib.h"
#    define OEPL_MFGLIB_FROM_SDK 1
#  endif
#endif

#ifndef OEPL_MFGLIB_FROM_SDK

/* EmberStatus 通常是 enum 或 uint8_t; 若工程已包含 ember-types.h 以它为准 */
#if defined(__has_include)
#  if __has_include("ember-types.h")
#    include "ember-types.h"
#  elif __has_include("af-types.h")
#    include "af-types.h"
#  endif
#endif

#ifndef EMBER_STATUS_DEFINED
typedef uint8_t EmberStatus;
#endif

/* EM3581 上真实回调原型: 帧指针 + LQI + RSSI */
typedef void (*MfglibRxCallback)(uint8_t *packet,
                                 uint8_t  linkQuality,
                                 int8_t   rssi);

EmberStatus mfglibStart(MfglibRxCallback rxCallback);
EmberStatus mfglibEnd(void);

/* packet[0] = PSDU 长度; 帧从 packet[1] 开始, FCS 由 radio 硬件补齐 */
EmberStatus mfglibSendPacket(uint8_t *packet, uint8_t length);

EmberStatus mfglibSetChannel(uint8_t channel);
EmberStatus mfglibSetPower(uint16_t txPowerMode, int8_t power);

#endif /* OEPL_MFGLIB_FROM_SDK */

#endif /* OEPL_MFGLIB_PORT_H */
