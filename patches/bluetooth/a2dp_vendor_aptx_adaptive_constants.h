/*
 * Copyright (c) 2018-2024, The Linux Foundation. All rights reserved.
 * Copyright (C) 2026 muyu-aptx-lossless-pixelos17
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

//
// A2DP constants for aptX-Adaptive (R2.1 / R2.2 Lossless) codec
//

#ifndef A2DP_VENDOR_APTX_ADAPTIVE_CONSTANTS_H
#define A2DP_VENDOR_APTX_ADAPTIVE_CONSTANTS_H

/* aptX-adaptive codec specific settings */
#define A2DP_APTX_ADAPTIVE_CODEC_LEN 42
#define A2DP_APTX_ADAPTIVE_CODEC_FEATURE_LEN 26
#define A2DP_APTX_ADAPTIVE_RESERVED_DATA \
  (A2DP_APTX_ADAPTIVE_CODEC_LEN - (A2DP_APTX_ADAPTIVE_CODEC_FEATURE_LEN + 2))

/* Vendor & Codec IDs (Qualcomm Technologies International, Ltd.) */
#define A2DP_APTX_ADAPTIVE_VENDOR_ID (0x000000D7)
#define A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH (0x00AD)

/* Sampling Frequencies */
#define A2DP_APTX_ADAPTIVE_SAMPLERATE_44100 (0x40)
#define A2DP_APTX_ADAPTIVE_SAMPLERATE_48000 (0x10)
#define A2DP_APTX_ADAPTIVE_SAMPLERATE_96000 (0xA0)

/* Source Types */
#define A2DP_APTX_ADAPTIVE_SOURCE_TYPE_1 (0x00)
#define A2DP_APTX_ADAPTIVE_SOURCE_TYPE_2 (0x02)
#define A2DP_APTX_ADAPTIVE_SOURCE_TYPE_3 (0x04)
#define A2DP_APTX_ADAPTIVE_SOURCE_TYPE_4 (0x06)

/* Channel Modes */
#define A2DP_APTX_ADAPTIVE_CHANNELS_MONO (0x01)
#define A2DP_APTX_ADAPTIVE_CHANNELS_STEREO (0x02)
#define A2DP_APTX_ADAPTIVE_CHANNELS_TWS_STEREO (0x04)
#define A2DP_APTX_ADAPTIVE_CHANNELS_JOINT_STEREO (0x08)
#define A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO (0x10)
#define A2DP_APTX_ADAPTIVE_CHANNELS_TWS_PLUS (0x20)

/* Default Time-To-Play & Capability Extension bytes */
#define A2DP_APTX_ADAPTIVE_TTP_LL_0 0x50
#define A2DP_APTX_ADAPTIVE_TTP_LL_1 0x64
#define A2DP_APTX_ADAPTIVE_TTP_HQ_0 0x64
#define A2DP_APTX_ADAPTIVE_TTP_HQ_1 0x64
#define A2DP_APTX_ADAPTIVE_TTP_TWS_0 0xFF
#define A2DP_APTX_ADAPTIVE_TTP_TWS_1 0xFF
#define A2DP_APTX_ADAPTIVE_RESERVED_13THBYTE 0x00
#define A2DP_APTX_ADAPTIVE_RESERVED_14THBYTE 0x00
#define A2DP_APTX_ADAPTIVE_RESERVED_15THBYTE 0x00
#define A2DP_APTX_ADAPTIVE_EOC0 0x00
#define A2DP_APTX_ADAPTIVE_EOC1 0xAA

#define A2DP_APTX_ADAPTIVE_CAP_EXT_VER_NUM (0x01)
#define A2DP_APTX_ADAPTIVE_SUPPORTED_FEATURES (0x0F000000)
#define A2DP_APTX_ADAPTIVE_R2_1_SUPPORTED_FEATURES (0x0F000003)
#define A2DP_APTX_ADAPTIVE_R2_2_SUPPORTED_FEATURES (0x0F000017)
#define A2DP_APTX_ADAPTIVE_FIRST_SETUP_PREF (0x02)
#define A2DP_APTX_ADAPTIVE_SECOND_SETUP_PREF (0x03)
#define A2DP_APTX_ADAPTIVE_THIRD_SETUP_PREF (0x03)
#define A2DP_APTX_ADAPTIVE_FOURTH_SETUP_PREF (0x03)

#define A2DP_APTX_ADAPTIVE_SOURCE_SPILT_TX_SUPPORTED (0x00000004)
#define A2DP_APTX_ADAPTIVE_OTHER_FEATURES_NONE (0x00000000)
#define CHANNEL_MODE_BACK_CHANNEL_MASK (0x1F000000)

/* aptX-adaptive R2.2 Lossless capability signaling via codec_specific_3 */
#define APTX_ADAPTIVE_R2_2_SUPPORT_MASK (0x00003000)
#define APTX_ADAPTIVE_R2_2_SUPPORT_NOT_AVAILABLE (0x00001000)
#define APTX_ADAPTIVE_R2_2_SUPPORT_AVAILABLE (0x00002000)
#define APTX_ADAPTIVE_SINK_R2_2_SUPPORT_CAP (0x00000080)

/* codec_specific_1 mode selectors (optional override from UI/Settings) */
#define APTX_ADAPTIVE_MODE_HQ (0x1000)
#define APTX_ADAPTIVE_MODE_LL (0x2000)
#define APTX_ADAPTIVE_MODE_ULL (0x4000)

#endif  // A2DP_VENDOR_APTX_ADAPTIVE_CONSTANTS_H
