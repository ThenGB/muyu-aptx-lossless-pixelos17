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
// A2DP Codec API for aptX-Adaptive (R2.1 / R2.2 Lossless)
//

#ifndef A2DP_VENDOR_APTX_ADAPTIVE_H
#define A2DP_VENDOR_APTX_ADAPTIVE_H

#include <stddef.h>
#include <stdint.h>

#include <string>

#include "internal_include/bt_target.h"
#include "stack/include/a2dp_codec_api.h"
#include "stack/include/a2dp_constants.h"
#include "stack/include/a2dp_vendor_aptx_adaptive_constants.h"
#include "stack/include/avdt_api.h"
#include "stack/include/bt_hdr.h"

class A2dpCodecConfigAptxAdaptive : public A2dpCodecConfig {
public:
  A2dpCodecConfigAptxAdaptive(btav_a2dp_codec_priority_t codec_priority);
  virtual ~A2dpCodecConfigAptxAdaptive();

  bool init() override;
  tA2DP_STATUS setCodecConfig(const uint8_t* p_peer_codec_info, bool is_capability,
                              uint8_t* p_result_codec_config) override;
  bool setPeerCodecCapabilities(const uint8_t* p_peer_codec_capabilities) override;
  int getTrackBitRate() const override;

private:
  bool useRtpHeaderMarkerBit() const override;
  void debug_codec_dump(int fd) override;
};

/* Vendor-specific data embedded in the 42-byte aptX Adaptive CIE */
typedef struct {
  uint8_t ttp_ll_0;
  uint8_t ttp_ll_1;
  uint8_t ttp_hq_0;
  uint8_t ttp_hq_1;
  uint8_t ttp_tws_0;
  uint8_t ttp_tws_1;
  uint8_t reserved_15thbyte;

  /* Capability Extension (R2.0 / R2.1 / R2.2 Lossless) */
  uint8_t cap_ext_ver_num;
  uint32_t aptx_adaptive_sup_features;
  uint8_t first_setup_pref;
  uint8_t second_setup_pref;
  uint8_t third_setup_pref;
  uint8_t fourth_setup_pref;
  uint8_t eoc0;
  uint8_t eoc1;
} tA2DP_APTX_ADAPTIVE_VENDOR_DATA;

typedef struct {
  uint32_t vendorId;
  uint16_t codecId;
  uint8_t sampleRate;
  uint8_t sourceType;
  uint8_t channelMode;
  tA2DP_APTX_ADAPTIVE_VENDOR_DATA aptx_data;
  btav_a2dp_codec_bits_per_sample_t bits_per_sample;
  uint8_t reserved_data[A2DP_APTX_ADAPTIVE_RESERVED_DATA];
} tA2DP_APTX_ADAPTIVE_CIE;

bool A2DP_GetAptxAdaptiveCIE(const uint8_t* p_codec_info, tA2DP_APTX_ADAPTIVE_CIE* cfg_cie);
bool A2DP_IsCodecValidAptxAdaptive(const uint8_t* p_codec_info);
bool A2DP_VendorUsesRtpHeaderAptxAdaptive(bool content_protection_enabled,
                                          const uint8_t* p_codec_info);
bool A2DP_VendorCodecTypeEqualsAptxAdaptive(const uint8_t* p_codec_info_a,
                                            const uint8_t* p_codec_info_b);
bool A2DP_VendorCodecEqualsAptxAdaptive(const uint8_t* p_codec_info_a,
                                        const uint8_t* p_codec_info_b);
int A2DP_VendorGetTrackSampleRateAptxAdaptive(const uint8_t* p_codec_info);
int A2DP_VendorGetTrackBitsPerSampleAptxAdaptive(const uint8_t* p_codec_info);
int A2DP_VendorGetTrackChannelCountAptxAdaptive(const uint8_t* p_codec_info);
bool A2DP_VendorGetPacketTimestampAptxAdaptive(const uint8_t* p_codec_info, const uint8_t* p_data,
                                               uint32_t* p_timestamp);
bool A2DP_VendorBuildCodecHeaderAptxAdaptive(const uint8_t* p_codec_info, BT_HDR* p_buf,
                                             uint16_t frames_per_packet);
std::string A2DP_VendorCodecInfoStringAptxAdaptive(const uint8_t* p_codec_info);
const tA2DP_ENCODER_INTERFACE* A2DP_VendorGetEncoderInterfaceAptxAdaptive(
        const uint8_t* p_codec_info);
bool A2DP_VendorAdjustCodecAptxAdaptive(uint8_t* p_codec_info);
bool A2DP_VendorInitCodecConfigAptxAdaptive(AvdtpSepConfig* p_cfg);

#endif  // A2DP_VENDOR_APTX_ADAPTIVE_H
