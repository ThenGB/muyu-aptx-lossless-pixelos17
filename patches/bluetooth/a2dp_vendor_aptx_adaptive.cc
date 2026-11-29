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

/******************************************************************************
 *
 *  Utility functions to help build and parse the aptX-Adaptive (R2.1 / R2.2
 *  Lossless) Codec Information Element for Qualcomm A2DP Hardware Offload.
 *
 ******************************************************************************/

#define LOG_TAG "bluetooth-a2dp"

#include "stack/include/a2dp_vendor_aptx_adaptive.h"

#include <bluetooth/log.h>
#include <stdio.h>
#include <string.h>

#include <cstdint>
#include <mutex>
#include <sstream>
#include <string>

#include "hardware/bt_av.h"
#include "internal_include/bt_trace.h"
#include "osi/include/properties.h"
#include "stack/include/a2dp_api.h"
#include "stack/include/a2dp_codec_api.h"
#include "stack/include/a2dp_constants.h"
#include "stack/include/a2dp_vendor.h"
#include "stack/include/a2dp_vendor_aptx_adaptive_constants.h"
#include "stack/include/avdt_api.h"
#include "stack/include/bt_hdr.h"

using namespace bluetooth;

/* Source capabilities for aptX-Adaptive R2.2 (Lossless + 48kHz + 96kHz) offload */
static const tA2DP_APTX_ADAPTIVE_CIE a2dp_aptx_adaptive_r2_2_offload_caps = {
        A2DP_APTX_ADAPTIVE_VENDOR_ID,          /* vendorId */
        A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH, /* codecId */
        A2DP_APTX_ADAPTIVE_SAMPLERATE_44100 | A2DP_APTX_ADAPTIVE_SAMPLERATE_48000 |
                A2DP_APTX_ADAPTIVE_SAMPLERATE_96000, /* sampleRate */
        A2DP_APTX_ADAPTIVE_SOURCE_TYPE_1,            /* sourceType (offload) */
        (A2DP_APTX_ADAPTIVE_CHANNELS_JOINT_STEREO | A2DP_APTX_ADAPTIVE_CHANNELS_STEREO |
         A2DP_APTX_ADAPTIVE_CHANNELS_TWS_STEREO | A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO |
         A2DP_APTX_ADAPTIVE_CHANNELS_TWS_PLUS), /* channelMode */
        {A2DP_APTX_ADAPTIVE_TTP_LL_0, A2DP_APTX_ADAPTIVE_TTP_LL_1, A2DP_APTX_ADAPTIVE_TTP_HQ_0,
         A2DP_APTX_ADAPTIVE_TTP_HQ_1, A2DP_APTX_ADAPTIVE_TTP_TWS_0, A2DP_APTX_ADAPTIVE_TTP_TWS_1,
         A2DP_APTX_ADAPTIVE_RESERVED_15THBYTE, A2DP_APTX_ADAPTIVE_CAP_EXT_VER_NUM,
         A2DP_APTX_ADAPTIVE_R2_2_SUPPORTED_FEATURES, A2DP_APTX_ADAPTIVE_FIRST_SETUP_PREF,
         A2DP_APTX_ADAPTIVE_SECOND_SETUP_PREF, A2DP_APTX_ADAPTIVE_THIRD_SETUP_PREF,
         A2DP_APTX_ADAPTIVE_FOURTH_SETUP_PREF, A2DP_APTX_ADAPTIVE_EOC0, A2DP_APTX_ADAPTIVE_EOC1},
        BTAV_A2DP_CODEC_BITS_PER_SAMPLE_24, /* bits_per_sample */
        {0}};

/* Offload-only encoder interface stubs (actual encoding runs on Qualcomm ADSP) */
static void a2dp_aptx_adaptive_encoder_init(const tA2DP_ENCODER_INIT_PEER_PARAMS* /*p_peer_params*/,
                                            A2dpCodecConfig* /*p_codec_config*/,
                                            a2dp_source_read_callback_t /*read_callback*/,
                                            a2dp_source_enqueue_callback_t /*enqueue_callback*/) {}
static void a2dp_aptx_adaptive_encoder_cleanup(void) {}
static void a2dp_aptx_adaptive_feeding_reset(void) {}
static void a2dp_aptx_adaptive_feeding_flush(void) {}
static uint64_t a2dp_aptx_adaptive_get_encoder_interval_ms(void) { return 20; }
static int a2dp_aptx_adaptive_get_effective_frame_size(void) { return 0; }
static void a2dp_aptx_adaptive_send_frames(uint64_t /*timestamp_us*/) {}

static const tA2DP_ENCODER_INTERFACE a2dp_encoder_interface_aptx_adaptive = {
        a2dp_aptx_adaptive_encoder_init,
        a2dp_aptx_adaptive_encoder_cleanup,
        a2dp_aptx_adaptive_feeding_reset,
        a2dp_aptx_adaptive_feeding_flush,
        a2dp_aptx_adaptive_get_encoder_interval_ms,
        a2dp_aptx_adaptive_get_effective_frame_size,
        a2dp_aptx_adaptive_send_frames,
        nullptr  // set_transmit_queue_length
};

static bool is_aptx_adaptive_disabled() {
  return osi_property_get_bool("persist.bluetooth.aptx_adaptive.disabled", false);
}

static bool is_aptx_adaptive_r2_2_enabled() {
  return osi_property_get_bool("persist.bluetooth.aptx_lossless.enabled", true);
}

// Explicitly serialize the 42-byte CIE (+ 1 byte LOSC = 43 bytes) without struct-padding UB.
static bool A2DP_BuildInfoAptxAdaptive(uint8_t media_type, const tA2DP_APTX_ADAPTIVE_CIE* p_ie,
                                       uint8_t* p_result) {
  if (p_ie == nullptr || p_result == nullptr) {
    return false;
  }

  static_assert(AVDT_CODEC_SIZE >= A2DP_APTX_ADAPTIVE_CODEC_LEN + 1,
                "AVDT_CODEC_SIZE must hold the 43-byte aptX Adaptive CIE");

  uint8_t* p = p_result;
  *p++ = A2DP_APTX_ADAPTIVE_CODEC_LEN;
  *p++ = (media_type << 4);
  *p++ = A2DP_MEDIA_CT_NON_A2DP;
  *p++ = (uint8_t)(p_ie->vendorId & 0x000000FF);
  *p++ = (uint8_t)((p_ie->vendorId & 0x0000FF00) >> 8);
  *p++ = (uint8_t)((p_ie->vendorId & 0x00FF0000) >> 16);
  *p++ = (uint8_t)((p_ie->vendorId & 0xFF000000) >> 24);
  *p++ = (uint8_t)(p_ie->codecId & 0x00FF);
  *p++ = (uint8_t)((p_ie->codecId & 0xFF00) >> 8);
  *p++ = p_ie->sampleRate | p_ie->sourceType;
  *p++ = p_ie->channelMode;

  /* 18 bytes of tA2DP_APTX_ADAPTIVE_VENDOR_DATA in exact OTA wire order */
  *p++ = p_ie->aptx_data.ttp_ll_0;
  *p++ = p_ie->aptx_data.ttp_ll_1;
  *p++ = p_ie->aptx_data.ttp_hq_0;
  *p++ = p_ie->aptx_data.ttp_hq_1;
  *p++ = p_ie->aptx_data.ttp_tws_0;
  *p++ = p_ie->aptx_data.ttp_tws_1;
  *p++ = p_ie->aptx_data.reserved_15thbyte;
  *p++ = p_ie->aptx_data.cap_ext_ver_num;
  *p++ = (uint8_t)(p_ie->aptx_data.aptx_adaptive_sup_features & 0x000000FF);
  *p++ = (uint8_t)((p_ie->aptx_data.aptx_adaptive_sup_features & 0x0000FF00) >> 8);
  *p++ = (uint8_t)((p_ie->aptx_data.aptx_adaptive_sup_features & 0x00FF0000) >> 16);
  *p++ = (uint8_t)((p_ie->aptx_data.aptx_adaptive_sup_features & 0xFF000000) >> 24);
  *p++ = p_ie->aptx_data.first_setup_pref;
  *p++ = p_ie->aptx_data.second_setup_pref;
  *p++ = p_ie->aptx_data.third_setup_pref;
  *p++ = p_ie->aptx_data.fourth_setup_pref;
  *p++ = p_ie->aptx_data.eoc0;
  *p++ = p_ie->aptx_data.eoc1;

  memset(p, 0x00, A2DP_APTX_ADAPTIVE_RESERVED_DATA);
  return true;
}

static tA2DP_STATUS A2DP_ParseInfoAptxAdaptive(tA2DP_APTX_ADAPTIVE_CIE* p_ie,
                                               const uint8_t* p_codec_info, bool is_capability) {
  if (p_ie == nullptr || p_codec_info == nullptr) {
    return AVDTP_UNSUPPORTED_CONFIGURATION;
  }

  memset(p_ie, 0, sizeof(*p_ie));

  const uint8_t* p = p_codec_info;
  uint8_t losc = *p++;
  if (losc != A2DP_APTX_ADAPTIVE_CODEC_LEN) {
    return AVDTP_UNSUPPORTED_CONFIGURATION;
  }

  uint8_t media_type = (*p++) >> 4;
  tA2DP_CODEC_TYPE codec_type = static_cast<tA2DP_CODEC_TYPE>(*p++);
  if (media_type != AVDT_MEDIA_TYPE_AUDIO || codec_type != A2DP_MEDIA_CT_NON_A2DP) {
    return AVDTP_UNSUPPORTED_CONFIGURATION;
  }

  p_ie->vendorId = ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
                   ((uint32_t)p[3] << 24);
  p += 4;
  p_ie->codecId = ((uint16_t)p[0]) | ((uint16_t)p[1] << 8);
  p += 2;
  if (p_ie->vendorId != A2DP_APTX_ADAPTIVE_VENDOR_ID ||
      p_ie->codecId != A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH) {
    return AVDTP_UNSUPPORTED_CONFIGURATION;
  }

  p_ie->sourceType = *p & 0x07;
  p_ie->sampleRate = *p & 0xF8;
  p++;

  p_ie->channelMode = *p & 0x3F;
  p++;

  /* Parse 18 bytes of vendor data in exact OTA wire order */
  p_ie->aptx_data.ttp_ll_0 = *p++;
  p_ie->aptx_data.ttp_ll_1 = *p++;
  p_ie->aptx_data.ttp_hq_0 = *p++;
  p_ie->aptx_data.ttp_hq_1 = *p++;
  p_ie->aptx_data.ttp_tws_0 = *p++;
  p_ie->aptx_data.ttp_tws_1 = *p++;
  p_ie->aptx_data.reserved_15thbyte = *p++;
  p_ie->aptx_data.cap_ext_ver_num = *p++;
  p_ie->aptx_data.aptx_adaptive_sup_features = ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) |
                                               ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
  p += 4;
  p_ie->aptx_data.first_setup_pref = *p++;
  p_ie->aptx_data.second_setup_pref = *p++;
  p_ie->aptx_data.third_setup_pref = *p++;
  p_ie->aptx_data.fourth_setup_pref = *p++;
  p_ie->aptx_data.eoc0 = *p++;
  p_ie->aptx_data.eoc1 = *p++;

  p_ie->bits_per_sample = BTAV_A2DP_CODEC_BITS_PER_SAMPLE_24;

  if (is_capability) {
    if (A2DP_BitsSet(p_ie->sampleRate) == A2DP_SET_ZERO_BIT) {
      return A2DP_INVALID_SAMPLING_FREQUENCY;
    }
    if (A2DP_BitsSet(p_ie->channelMode) == A2DP_SET_ZERO_BIT) {
      return A2DP_INVALID_CHANNEL_MODE;
    }
    return A2DP_SUCCESS;
  }

  if (A2DP_BitsSet(p_ie->channelMode) != A2DP_SET_ONE_BIT) {
    return A2DP_INVALID_CHANNEL_MODE;
  }

  return A2DP_SUCCESS;
}

bool A2DP_GetAptxAdaptiveCIE(const uint8_t* p_codec_info, tA2DP_APTX_ADAPTIVE_CIE* cfg_cie) {
  return A2DP_ParseInfoAptxAdaptive(cfg_cie, p_codec_info, false) == A2DP_SUCCESS;
}

bool A2DP_IsCodecValidAptxAdaptive(const uint8_t* p_codec_info) {
  tA2DP_APTX_ADAPTIVE_CIE cfg_cie;
  return (A2DP_ParseInfoAptxAdaptive(&cfg_cie, p_codec_info, false) == A2DP_SUCCESS) ||
         (A2DP_ParseInfoAptxAdaptive(&cfg_cie, p_codec_info, true) == A2DP_SUCCESS);
}

bool A2DP_VendorUsesRtpHeaderAptxAdaptive(bool /*content_protection_enabled*/,
                                          const uint8_t* /*p_codec_info*/) {
  return true;
}

bool A2DP_VendorCodecTypeEqualsAptxAdaptive(const uint8_t* p_codec_info_a,
                                            const uint8_t* p_codec_info_b) {
  tA2DP_APTX_ADAPTIVE_CIE cie_a;
  tA2DP_APTX_ADAPTIVE_CIE cie_b;

  if (A2DP_ParseInfoAptxAdaptive(&cie_a, p_codec_info_a, true) != A2DP_SUCCESS) {
    return false;
  }
  if (A2DP_ParseInfoAptxAdaptive(&cie_b, p_codec_info_b, true) != A2DP_SUCCESS) {
    return false;
  }
  return true;
}

bool A2DP_VendorCodecEqualsAptxAdaptive(const uint8_t* p_codec_info_a,
                                        const uint8_t* p_codec_info_b) {
  tA2DP_APTX_ADAPTIVE_CIE cie_a;
  tA2DP_APTX_ADAPTIVE_CIE cie_b;

  if (A2DP_ParseInfoAptxAdaptive(&cie_a, p_codec_info_a, true) != A2DP_SUCCESS) {
    return false;
  }
  if (A2DP_ParseInfoAptxAdaptive(&cie_b, p_codec_info_b, true) != A2DP_SUCCESS) {
    return false;
  }

  return (cie_a.sampleRate == cie_b.sampleRate) && (cie_a.channelMode == cie_b.channelMode) &&
         (cie_a.aptx_data.aptx_adaptive_sup_features ==
          cie_b.aptx_data.aptx_adaptive_sup_features);
}

int A2DP_VendorGetTrackSampleRateAptxAdaptive(const uint8_t* p_codec_info) {
  tA2DP_APTX_ADAPTIVE_CIE cie;
  if (A2DP_ParseInfoAptxAdaptive(&cie, p_codec_info, false) != A2DP_SUCCESS) {
    return -1;
  }
  if (cie.sampleRate == A2DP_APTX_ADAPTIVE_SAMPLERATE_44100) {
    return 44100;
  }
  if (cie.sampleRate == A2DP_APTX_ADAPTIVE_SAMPLERATE_48000) {
    return 48000;
  }
  if (cie.sampleRate == A2DP_APTX_ADAPTIVE_SAMPLERATE_96000) {
    return 96000;
  }
  return -1;
}

int A2DP_VendorGetTrackBitsPerSampleAptxAdaptive(const uint8_t* p_codec_info) {
  tA2DP_APTX_ADAPTIVE_CIE cie;
  if (A2DP_ParseInfoAptxAdaptive(&cie, p_codec_info, false) != A2DP_SUCCESS) {
    return -1;
  }
  return 24;
}

int A2DP_VendorGetTrackChannelCountAptxAdaptive(const uint8_t* p_codec_info) {
  tA2DP_APTX_ADAPTIVE_CIE cie;
  if (A2DP_ParseInfoAptxAdaptive(&cie, p_codec_info, false) != A2DP_SUCCESS) {
    return -1;
  }
  switch (cie.channelMode) {
    case A2DP_APTX_ADAPTIVE_CHANNELS_MONO:
    case A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO:
      return 1;
    case A2DP_APTX_ADAPTIVE_CHANNELS_STEREO:
    case A2DP_APTX_ADAPTIVE_CHANNELS_JOINT_STEREO:
    case A2DP_APTX_ADAPTIVE_CHANNELS_TWS_STEREO:
    case A2DP_APTX_ADAPTIVE_CHANNELS_TWS_PLUS:
      return 2;
  }
  return -1;
}

bool A2DP_VendorGetPacketTimestampAptxAdaptive(const uint8_t* /*p_codec_info*/,
                                               const uint8_t* p_data, uint32_t* p_timestamp) {
  *p_timestamp = *(const uint32_t*)p_data;
  return true;
}

bool A2DP_VendorBuildCodecHeaderAptxAdaptive(const uint8_t* /*p_codec_info*/, BT_HDR* /*p_buf*/,
                                             uint16_t /*frames_per_packet*/) {
  return true;
}

std::string A2DP_VendorCodecInfoStringAptxAdaptive(const uint8_t* p_codec_info) {
  std::stringstream res;
  std::string field;
  tA2DP_APTX_ADAPTIVE_CIE cie;

  tA2DP_STATUS status = A2DP_ParseInfoAptxAdaptive(&cie, p_codec_info, true);
  if (status != A2DP_SUCCESS) {
    res << "A2DP_ParseInfoAptxAdaptive fail: " << loghex(static_cast<uint8_t>(status));
    return res.str();
  }

  bool is_r2_2 = (cie.aptx_data.cap_ext_ver_num == A2DP_APTX_ADAPTIVE_CAP_EXT_VER_NUM) &&
                 ((cie.aptx_data.aptx_adaptive_sup_features & APTX_ADAPTIVE_SINK_R2_2_SUPPORT_CAP) !=
                  0);
  res << "\tname: " << (is_r2_2 ? "aptX-Adaptive (R2.2 Lossless)" : "aptX-Adaptive") << "\n";

  field.clear();
  AppendField(&field, (cie.sampleRate == 0), "NONE");
  AppendField(&field, (cie.sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_44100), "44100");
  AppendField(&field, (cie.sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_48000), "48000");
  AppendField(&field, (cie.sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_96000), "96000");
  res << "\tsamp_freq: " << field << " (" << loghex(cie.sampleRate) << ")\n";

  field.clear();
  AppendField(&field, (cie.channelMode == 0), "NONE");
  AppendField(&field, (cie.channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_MONO), "Mono");
  AppendField(&field, (cie.channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO), "TWS-Mono");
  AppendField(&field, (cie.channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_STEREO), "Stereo");
  AppendField(&field, (cie.channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_JOINT_STEREO), "JointStereo");
  AppendField(&field, (cie.channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_TWS_STEREO), "TWS-Stereo");
  AppendField(&field, (cie.channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_TWS_PLUS), "TWS+");
  res << "\tch_mode: " << field << " (" << loghex(cie.channelMode) << ")\n";
  res << "\tcap_ext_ver: " << loghex(cie.aptx_data.cap_ext_ver_num)
      << " features: " << loghex(cie.aptx_data.aptx_adaptive_sup_features) << "\n";

  return res.str();
}

const tA2DP_ENCODER_INTERFACE* A2DP_VendorGetEncoderInterfaceAptxAdaptive(
        const uint8_t* p_codec_info) {
  if (!A2DP_IsCodecValidAptxAdaptive(p_codec_info)) {
    return nullptr;
  }
  return &a2dp_encoder_interface_aptx_adaptive;
}

bool A2DP_VendorAdjustCodecAptxAdaptive(uint8_t* p_codec_info) {
  tA2DP_APTX_ADAPTIVE_CIE cfg_cie;
  return A2DP_ParseInfoAptxAdaptive(&cfg_cie, p_codec_info, true) == A2DP_SUCCESS;
}

bool A2DP_VendorInitCodecConfigAptxAdaptive(AvdtpSepConfig* p_cfg) {
  if (is_aptx_adaptive_disabled()) {
    return false;
  }
  return A2DP_BuildInfoAptxAdaptive(AVDT_MEDIA_TYPE_AUDIO, &a2dp_aptx_adaptive_r2_2_offload_caps,
                                    p_cfg->codec_info);
}

A2dpCodecConfigAptxAdaptive::A2dpCodecConfigAptxAdaptive(btav_a2dp_codec_priority_t codec_priority)
    : A2dpCodecConfig(BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE,
                      bluetooth::a2dp::CodecId::APTX_ADAPTIVE, "aptX Adaptive", codec_priority) {
  codec_local_capability_.sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_44100 |
                                        BTAV_A2DP_CODEC_SAMPLE_RATE_48000 |
                                        BTAV_A2DP_CODEC_SAMPLE_RATE_96000;
  codec_local_capability_.bits_per_sample = BTAV_A2DP_CODEC_BITS_PER_SAMPLE_24;
  codec_local_capability_.channel_mode =
          BTAV_A2DP_CODEC_CHANNEL_MODE_MONO | BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO;
}

A2dpCodecConfigAptxAdaptive::~A2dpCodecConfigAptxAdaptive() {}

bool A2dpCodecConfigAptxAdaptive::init() {
  if (is_aptx_adaptive_disabled()) {
    log::info("aptX-Adaptive disabled by property");
    return false;
  }
  log::info("aptX-Adaptive (R2.2 Lossless) initialized for hardware offload");
  return true;
}

bool A2dpCodecConfigAptxAdaptive::useRtpHeaderMarkerBit() const { return false; }

int A2dpCodecConfigAptxAdaptive::getTrackBitRate() const {
  int samplerate = A2DP_VendorGetTrackSampleRateAptxAdaptive(ota_codec_config_.data());
  if (samplerate == 44100 &&
      ((codec_config_.codec_specific_3 & APTX_ADAPTIVE_R2_2_SUPPORT_MASK) ==
       APTX_ADAPTIVE_R2_2_SUPPORT_AVAILABLE)) {
    return 1200000;  // aptX Lossless up to ~1.2 Mbps
  }
  if (samplerate == 96000) {
    return 860000;  // aptX Adaptive 96kHz HQ
  }
  return 420000;  // aptX Adaptive 48kHz nominal HQ
}

static bool select_best_sample_rate(uint8_t sampleRate, bool prefer_lossless_44k,
                                    tA2DP_APTX_ADAPTIVE_CIE* p_result,
                                    btav_a2dp_codec_config_t* p_codec_config) {
  if (prefer_lossless_44k && (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_44100)) {
    p_result->sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_44100;
    p_codec_config->sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_44100;
    return true;
  }
  if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_48000) {
    p_result->sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_48000;
    p_codec_config->sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_48000;
    return true;
  }
  if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_96000) {
    p_result->sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_96000;
    p_codec_config->sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_96000;
    return true;
  }
  if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_44100) {
    p_result->sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_44100;
    p_codec_config->sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_44100;
    return true;
  }
  return false;
}

static bool select_audio_sample_rate(const btav_a2dp_codec_config_t* p_codec_audio_config,
                                     uint8_t sampleRate, tA2DP_APTX_ADAPTIVE_CIE* p_result,
                                     btav_a2dp_codec_config_t* p_codec_config) {
  switch (p_codec_audio_config->sample_rate) {
    case BTAV_A2DP_CODEC_SAMPLE_RATE_44100:
      if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_44100) {
        p_result->sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_44100;
        p_codec_config->sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_44100;
        return true;
      }
      break;
    case BTAV_A2DP_CODEC_SAMPLE_RATE_48000:
      if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_48000) {
        p_result->sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_48000;
        p_codec_config->sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_48000;
        return true;
      }
      break;
    case BTAV_A2DP_CODEC_SAMPLE_RATE_96000:
      if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_96000) {
        p_result->sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_96000;
        p_codec_config->sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_96000;
        return true;
      }
      break;
    default:
      break;
  }
  return false;
}

static bool select_best_channel_mode(uint8_t channelMode, tA2DP_APTX_ADAPTIVE_CIE* p_result,
                                     btav_a2dp_codec_config_t* p_codec_config) {
  if (channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_JOINT_STEREO) {
    p_result->channelMode = A2DP_APTX_ADAPTIVE_CHANNELS_JOINT_STEREO;
    p_codec_config->channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO;
    return true;
  }
  if (channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_TWS_PLUS) {
    p_result->channelMode = A2DP_APTX_ADAPTIVE_CHANNELS_TWS_PLUS;
    p_codec_config->channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO;
    return true;
  }
  if (channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_STEREO) {
    p_result->channelMode = A2DP_APTX_ADAPTIVE_CHANNELS_STEREO;
    p_codec_config->channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO;
    return true;
  }
  if (channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_TWS_STEREO) {
    p_result->channelMode = A2DP_APTX_ADAPTIVE_CHANNELS_TWS_STEREO;
    p_codec_config->channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO;
    return true;
  }
  if (channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_MONO) {
    p_result->channelMode = A2DP_APTX_ADAPTIVE_CHANNELS_MONO;
    p_codec_config->channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_MONO;
    return true;
  }
  if (channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO) {
    p_result->channelMode = A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO;
    p_codec_config->channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_MONO;
    return true;
  }
  return false;
}

static bool select_audio_channel_mode(const btav_a2dp_codec_config_t* p_codec_audio_config,
                                      uint8_t channelMode, tA2DP_APTX_ADAPTIVE_CIE* p_result,
                                      btav_a2dp_codec_config_t* p_codec_config) {
  switch (p_codec_audio_config->channel_mode) {
    case BTAV_A2DP_CODEC_CHANNEL_MODE_MONO:
      if (channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_MONO) {
        p_result->channelMode = A2DP_APTX_ADAPTIVE_CHANNELS_MONO;
        p_codec_config->channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_MONO;
        return true;
      }
      if (channelMode & A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO) {
        p_result->channelMode = A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO;
        p_codec_config->channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_MONO;
        return true;
      }
      break;
    case BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO:
      return select_best_channel_mode(
              channelMode & (A2DP_APTX_ADAPTIVE_CHANNELS_JOINT_STEREO |
                             A2DP_APTX_ADAPTIVE_CHANNELS_TWS_PLUS |
                             A2DP_APTX_ADAPTIVE_CHANNELS_STEREO |
                             A2DP_APTX_ADAPTIVE_CHANNELS_TWS_STEREO),
              p_result, p_codec_config);
    case BTAV_A2DP_CODEC_CHANNEL_MODE_NONE:
      break;
  }
  return false;
}

tA2DP_STATUS A2dpCodecConfigAptxAdaptive::setCodecConfig(const uint8_t* p_peer_codec_info,
                                                         bool is_capability,
                                                         uint8_t* p_result_codec_config) {
  std::lock_guard<std::recursive_mutex> lock(codec_mutex_);
  tA2DP_APTX_ADAPTIVE_CIE sink_info_cie;
  tA2DP_APTX_ADAPTIVE_CIE result_config_cie;
  tA2DP_APTX_ADAPTIVE_CIE local_caps = a2dp_aptx_adaptive_r2_2_offload_caps;
  uint8_t sampleRate;
  uint8_t channelMode;
  bool r2_2_lossless_active = false;

  // Save internal state
  btav_a2dp_codec_config_t saved_codec_config = codec_config_;
  btav_a2dp_codec_config_t saved_codec_selectable_capability = codec_selectable_capability_;
  btav_a2dp_codec_config_t saved_codec_user_config = codec_user_config_;
  btav_a2dp_codec_config_t saved_codec_audio_config = codec_audio_config_;
  bluetooth::a2dp::MediaCodecCapabilities saved_ota_codec_config = ota_codec_config_;
  bluetooth::a2dp::MediaCodecCapabilities saved_ota_codec_peer_capability =
          ota_codec_peer_capability_;
  bluetooth::a2dp::MediaCodecCapabilities saved_ota_codec_peer_config = ota_codec_peer_config_;

  tA2DP_STATUS status = A2DP_ParseInfoAptxAdaptive(&sink_info_cie, p_peer_codec_info, is_capability);
  if (status != A2DP_SUCCESS) {
    log::error("can't parse peer's aptX-Adaptive capabilities: error = {}", status);
    goto fail;
  }

  memset(&result_config_cie, 0, sizeof(result_config_cie));
  result_config_cie.vendorId = local_caps.vendorId;
  result_config_cie.codecId = local_caps.codecId;

  log::info("aptX-Adaptive peer cap_ext_ver=0x{:02x}, features=0x{:08x}, sr=0x{:02x}, ch=0x{:02x}",
            sink_info_cie.aptx_data.cap_ext_ver_num,
            sink_info_cie.aptx_data.aptx_adaptive_sup_features, sink_info_cie.sampleRate,
            sink_info_cie.channelMode);

  if (sink_info_cie.aptx_data.cap_ext_ver_num == 0) {
    log::info("Sink supports aptX-Adaptive R1.0");
    result_config_cie.aptx_data = sink_info_cie.aptx_data;
    local_caps.sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_48000;
    codec_config_.codec_specific_3 &= ~(int64_t)APTX_ADAPTIVE_R2_2_SUPPORT_MASK;
    codec_config_.codec_specific_3 |= (int64_t)APTX_ADAPTIVE_R2_2_SUPPORT_NOT_AVAILABLE;
  } else {
    uint8_t sink_byte_17th = (uint8_t)(sink_info_cie.aptx_data.aptx_adaptive_sup_features & 0xFF);
    uint8_t src_byte_17th = (uint8_t)(local_caps.aptx_data.aptx_adaptive_sup_features & 0xFF);
    uint8_t byte_negotiated_17th =
            (uint8_t)((((sink_byte_17th >> 4) | (src_byte_17th >> 4)) << 4) |
                      ((sink_byte_17th & src_byte_17th) & 0x0F));

    result_config_cie.aptx_data = local_caps.aptx_data;
    // Preserve sink TTP parameters if valid
    result_config_cie.aptx_data.ttp_ll_0 = sink_info_cie.aptx_data.ttp_ll_0;
    result_config_cie.aptx_data.ttp_ll_1 = sink_info_cie.aptx_data.ttp_ll_1;
    result_config_cie.aptx_data.ttp_hq_0 = sink_info_cie.aptx_data.ttp_hq_0;
    result_config_cie.aptx_data.ttp_hq_1 = sink_info_cie.aptx_data.ttp_hq_1;
    result_config_cie.aptx_data.ttp_tws_0 = sink_info_cie.aptx_data.ttp_tws_0;
    result_config_cie.aptx_data.ttp_tws_1 = sink_info_cie.aptx_data.ttp_tws_1;

    result_config_cie.aptx_data.aptx_adaptive_sup_features =
            (sink_info_cie.aptx_data.aptx_adaptive_sup_features & 0xFFFFFF00U) |
            byte_negotiated_17th;

    if (is_aptx_adaptive_r2_2_enabled() &&
        (sink_info_cie.aptx_data.aptx_adaptive_sup_features & APTX_ADAPTIVE_SINK_R2_2_SUPPORT_CAP) &&
        (sink_info_cie.aptx_data.cap_ext_ver_num == A2DP_APTX_ADAPTIVE_CAP_EXT_VER_NUM)) {
      log::info("Sink supports aptX-Adaptive R2.2 Lossless! negotiated_features=0x{:08x}",
                result_config_cie.aptx_data.aptx_adaptive_sup_features);
      r2_2_lossless_active = true;
      local_caps.sampleRate |= A2DP_APTX_ADAPTIVE_SAMPLERATE_44100;
      codec_config_.codec_specific_3 &= ~(int64_t)APTX_ADAPTIVE_R2_2_SUPPORT_MASK;
      codec_config_.codec_specific_3 |= (int64_t)APTX_ADAPTIVE_R2_2_SUPPORT_AVAILABLE;
    } else {
      log::info("Sink supports aptX-Adaptive R2.x (non-Lossless), negotiated_features=0x{:08x}",
                result_config_cie.aptx_data.aptx_adaptive_sup_features);
      local_caps.sampleRate &= ~A2DP_APTX_ADAPTIVE_SAMPLERATE_44100;
      codec_config_.codec_specific_3 &= ~(int64_t)APTX_ADAPTIVE_R2_2_SUPPORT_MASK;
      codec_config_.codec_specific_3 |= (int64_t)APTX_ADAPTIVE_R2_2_SUPPORT_NOT_AVAILABLE;
    }
  }

  // Select sampling frequency
  sampleRate = local_caps.sampleRate & sink_info_cie.sampleRate;
  codec_selectable_capability_.sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_NONE;
  if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_44100) {
    codec_selectable_capability_.sample_rate |= BTAV_A2DP_CODEC_SAMPLE_RATE_44100;
  }
  if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_48000) {
    codec_selectable_capability_.sample_rate |= BTAV_A2DP_CODEC_SAMPLE_RATE_48000;
  }
  if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_96000) {
    codec_selectable_capability_.sample_rate |= BTAV_A2DP_CODEC_SAMPLE_RATE_96000;
  }

  codec_config_.sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_NONE;
  switch (codec_user_config_.sample_rate) {
    case BTAV_A2DP_CODEC_SAMPLE_RATE_44100:
      if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_44100) {
        result_config_cie.sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_44100;
        codec_config_.sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_44100;
      }
      break;
    case BTAV_A2DP_CODEC_SAMPLE_RATE_48000:
      if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_48000) {
        result_config_cie.sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_48000;
        codec_config_.sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_48000;
      }
      break;
    case BTAV_A2DP_CODEC_SAMPLE_RATE_96000:
      if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_96000) {
        result_config_cie.sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_96000;
        codec_config_.sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_96000;
      }
      break;
    default:
      break;
  }

  if (codec_config_.sample_rate == BTAV_A2DP_CODEC_SAMPLE_RATE_NONE) {
    if (r2_2_lossless_active && (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_44100)) {
      // Prioritize 44.1kHz when R2.2 Lossless is available and user did not force another rate
      result_config_cie.sampleRate = A2DP_APTX_ADAPTIVE_SAMPLERATE_44100;
      codec_config_.sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_44100;
    } else if (!select_audio_sample_rate(&codec_audio_config_, sampleRate, &result_config_cie,
                                         &codec_config_)) {
      select_best_sample_rate(sampleRate, r2_2_lossless_active, &result_config_cie, &codec_config_);
    }
  }
  if (codec_config_.sample_rate == BTAV_A2DP_CODEC_SAMPLE_RATE_NONE) {
    log::error("cannot match aptX-Adaptive sample rate: local=0x{:x} peer=0x{:x}",
               local_caps.sampleRate, sink_info_cie.sampleRate);
    status = A2DP_NOT_SUPPORTED_SAMPLING_FREQUENCY;
    goto fail;
  }

  // Bits per sample: QTI AIDL V3 HAL advertises 24-bit exclusively for aptX Adaptive
  codec_selectable_capability_.bits_per_sample = BTAV_A2DP_CODEC_BITS_PER_SAMPLE_24;
  codec_config_.bits_per_sample = BTAV_A2DP_CODEC_BITS_PER_SAMPLE_24;

  // Select channel mode
  channelMode = local_caps.channelMode & sink_info_cie.channelMode;
  codec_selectable_capability_.channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_NONE;
  if (channelMode & (A2DP_APTX_ADAPTIVE_CHANNELS_MONO | A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO)) {
    codec_selectable_capability_.channel_mode |= BTAV_A2DP_CODEC_CHANNEL_MODE_MONO;
  }
  if (channelMode & (A2DP_APTX_ADAPTIVE_CHANNELS_STEREO | A2DP_APTX_ADAPTIVE_CHANNELS_JOINT_STEREO |
                     A2DP_APTX_ADAPTIVE_CHANNELS_TWS_STEREO |
                     A2DP_APTX_ADAPTIVE_CHANNELS_TWS_PLUS)) {
    codec_selectable_capability_.channel_mode |= BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO;
  }

  codec_config_.channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_NONE;
  if (codec_user_config_.channel_mode != BTAV_A2DP_CODEC_CHANNEL_MODE_NONE) {
    select_audio_channel_mode(&codec_user_config_, channelMode, &result_config_cie, &codec_config_);
  }
  if (codec_config_.channel_mode == BTAV_A2DP_CODEC_CHANNEL_MODE_NONE) {
    if (!select_audio_channel_mode(&codec_audio_config_, channelMode, &result_config_cie,
                                   &codec_config_)) {
      select_best_channel_mode(channelMode, &result_config_cie, &codec_config_);
    }
  }
  if (codec_config_.channel_mode == BTAV_A2DP_CODEC_CHANNEL_MODE_NONE) {
    log::error("cannot match aptX-Adaptive channel mode: local=0x{:x} peer=0x{:x}",
               local_caps.channelMode, sink_info_cie.channelMode);
    status = A2DP_NOT_SUPPORTED_CHANNEL_MODE;
    goto fail;
  }

  result_config_cie.sourceType = local_caps.sourceType;
  memset(result_config_cie.reserved_data, 0, sizeof(result_config_cie.reserved_data));

  if (!A2DP_BuildInfoAptxAdaptive(AVDT_MEDIA_TYPE_AUDIO, &result_config_cie,
                                  p_result_codec_config)) {
    status = AVDTP_UNSUPPORTED_CONFIGURATION;
    goto fail;
  }

  // Copy user-provided codec-specific fields without clobbering R2.2 Lossless status bits
  if (codec_user_config_.codec_specific_1 != 0) {
    codec_config_.codec_specific_1 = codec_user_config_.codec_specific_1;
  }
  if (codec_user_config_.codec_specific_2 != 0) {
    codec_config_.codec_specific_2 = codec_user_config_.codec_specific_2;
  }
  if (codec_user_config_.codec_specific_3 != 0) {
    int64_t r2_2_bits = codec_config_.codec_specific_3 & (int64_t)APTX_ADAPTIVE_R2_2_SUPPORT_MASK;
    codec_config_.codec_specific_3 =
            (codec_user_config_.codec_specific_3 & ~(int64_t)APTX_ADAPTIVE_R2_2_SUPPORT_MASK) |
            r2_2_bits;
  }
  codec_config_.codec_specific_4 = ((int64_t)channelMode << 24) & (int64_t)CHANNEL_MODE_BACK_CHANNEL_MASK;

  if (is_capability) {
    log::assert_that(A2DP_BuildInfoAptxAdaptive(AVDT_MEDIA_TYPE_AUDIO, &sink_info_cie,
                                                ota_codec_peer_capability_.data()),
                     "Failed to build aptX-Adaptive peer capabilities");
  } else {
    log::assert_that(A2DP_BuildInfoAptxAdaptive(AVDT_MEDIA_TYPE_AUDIO, &sink_info_cie,
                                                ota_codec_peer_config_.data()),
                     "Failed to build aptX-Adaptive peer config");
  }
  log::assert_that(A2DP_BuildInfoAptxAdaptive(AVDT_MEDIA_TYPE_AUDIO, &result_config_cie,
                                              ota_codec_config_.data()),
                   "Failed to build aptX-Adaptive result config");

  return A2DP_SUCCESS;

fail:
  codec_config_ = saved_codec_config;
  codec_selectable_capability_ = saved_codec_selectable_capability;
  codec_user_config_ = saved_codec_user_config;
  codec_audio_config_ = saved_codec_audio_config;
  ota_codec_config_ = saved_ota_codec_config;
  ota_codec_peer_capability_ = saved_ota_codec_peer_capability;
  ota_codec_peer_config_ = saved_ota_codec_peer_config;
  return status;
}

bool A2dpCodecConfigAptxAdaptive::setPeerCodecCapabilities(
        const uint8_t* p_peer_codec_capabilities) {
  std::lock_guard<std::recursive_mutex> lock(codec_mutex_);
  tA2DP_APTX_ADAPTIVE_CIE peer_info_cie;

  btav_a2dp_codec_config_t saved_codec_selectable_capability = codec_selectable_capability_;
  bluetooth::a2dp::MediaCodecCapabilities saved_ota_codec_peer_capability =
          ota_codec_peer_capability_;

  tA2DP_STATUS status = A2DP_ParseInfoAptxAdaptive(&peer_info_cie, p_peer_codec_capabilities, true);
  if (status != A2DP_SUCCESS) {
    log::error("can't parse peer's aptX-Adaptive capabilities: error = {}", status);
    goto fail;
  }

  uint8_t sampleRate;
  sampleRate = a2dp_aptx_adaptive_r2_2_offload_caps.sampleRate & peer_info_cie.sampleRate;
  codec_selectable_capability_.sample_rate = BTAV_A2DP_CODEC_SAMPLE_RATE_NONE;
  if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_44100) {
    codec_selectable_capability_.sample_rate |= BTAV_A2DP_CODEC_SAMPLE_RATE_44100;
  }
  if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_48000) {
    codec_selectable_capability_.sample_rate |= BTAV_A2DP_CODEC_SAMPLE_RATE_48000;
  }
  if (sampleRate & A2DP_APTX_ADAPTIVE_SAMPLERATE_96000) {
    codec_selectable_capability_.sample_rate |= BTAV_A2DP_CODEC_SAMPLE_RATE_96000;
  }

  codec_selectable_capability_.bits_per_sample = BTAV_A2DP_CODEC_BITS_PER_SAMPLE_24;

  uint8_t channelMode;
  channelMode = a2dp_aptx_adaptive_r2_2_offload_caps.channelMode & peer_info_cie.channelMode;
  codec_selectable_capability_.channel_mode = BTAV_A2DP_CODEC_CHANNEL_MODE_NONE;
  if (channelMode & (A2DP_APTX_ADAPTIVE_CHANNELS_MONO | A2DP_APTX_ADAPTIVE_CHANNELS_TWS_MONO)) {
    codec_selectable_capability_.channel_mode |= BTAV_A2DP_CODEC_CHANNEL_MODE_MONO;
  }
  if (channelMode & (A2DP_APTX_ADAPTIVE_CHANNELS_STEREO | A2DP_APTX_ADAPTIVE_CHANNELS_JOINT_STEREO |
                     A2DP_APTX_ADAPTIVE_CHANNELS_TWS_STEREO |
                     A2DP_APTX_ADAPTIVE_CHANNELS_TWS_PLUS)) {
    codec_selectable_capability_.channel_mode |= BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO;
  }

  log::assert_that(A2DP_BuildInfoAptxAdaptive(AVDT_MEDIA_TYPE_AUDIO, &peer_info_cie,
                                              ota_codec_peer_capability_.data()),
                   "Failed to build aptX-Adaptive peer capabilities");
  return true;

fail:
  codec_selectable_capability_ = saved_codec_selectable_capability;
  ota_codec_peer_capability_ = saved_ota_codec_peer_capability;
  return false;
}

void A2dpCodecConfigAptxAdaptive::debug_codec_dump(int fd) {
  A2dpCodecConfig::debug_codec_dump(fd);
  dprintf(fd, "  aptX-Adaptive R2.2 Lossless supported: %s\n",
          ((codec_config_.codec_specific_3 & APTX_ADAPTIVE_R2_2_SUPPORT_MASK) ==
           APTX_ADAPTIVE_R2_2_SUPPORT_AVAILABLE)
                  ? "true"
                  : "false");
}
