#!/usr/bin/env python3
"""
Apply aptX Adaptive R2.1 / R2.2 Lossless (Qualcomm AIDL V3 offload) patches
to PixelOS 17's packages/modules/Bluetooth tree.

Usage:
  python3 apply_bt_patch.py /path/to/packages/modules/Bluetooth
"""

import os
import shutil
import sys
from pathlib import Path


def replace_once(path: Path, old: str, new: str, label: str) -> None:
    text = path.read_text(encoding="utf-8")
    if new in text:
        print(f"  [SKIP] {label} (already applied in {path.name})")
        return
    count = text.count(old)
    if count != 1:
        raise RuntimeError(
            f"Patch '{label}' failed on {path}: expected 1 match, found {count}.\n"
            f"--- TARGET ---\n{old}\n--------------"
        )
    path.write_text(text.replace(old, new, 1), encoding="utf-8")
    print(f"  [OK]   {label} ({path.name})")


def replace_all(path: Path, old: str, new: str, label: str, min_count: int = 1) -> None:
    text = path.read_text(encoding="utf-8")
    if new in text:
        print(f"  [SKIP] {label} (already applied in {path.name})")
        return
    count = text.count(old)
    if count < min_count:
        raise RuntimeError(
            f"Patch '{label}' failed on {path}: expected >= {min_count} matches, found {count}."
        )
    path.write_text(text.replace(old, new), encoding="utf-8")
    print(f"  [OK]   {label} ({path.name}, {count} occurrences)")


def patch_bt_av_h(bt_root: Path) -> None:
    p = bt_root / "system/include/hardware/bt_av.h"
    replace_once(
        p,
        """  BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5,

  BTAV_A2DP_CODEC_INDEX_SOURCE_MAX,

  // Range of codec indexes reserved for Offload codec extensibility.
  // Indexes in this range will be allocated for offloaded codecs
  // that the stack does not recognize.
  BTAV_A2DP_CODEC_INDEX_SOURCE_EXT_MIN = BTAV_A2DP_CODEC_INDEX_SOURCE_MAX,
  BTAV_A2DP_CODEC_INDEX_SOURCE_EXT_MAX = BTAV_A2DP_CODEC_INDEX_SOURCE_EXT_MIN + 4,""",
        """  BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5,
  BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE,

  BTAV_A2DP_CODEC_INDEX_SOURCE_MAX,

  // Range of codec indexes reserved for Offload codec extensibility.
  // Reclaim 1 slot so BTAV_A2DP_CODEC_INDEX_SINK_MIN stays at 12 (ABI-safe).
  BTAV_A2DP_CODEC_INDEX_SOURCE_EXT_MIN = BTAV_A2DP_CODEC_INDEX_SOURCE_MAX,
  BTAV_A2DP_CODEC_INDEX_SOURCE_EXT_MAX = BTAV_A2DP_CODEC_INDEX_SOURCE_EXT_MIN + 3,""",
        "bt_av.h: add BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE (ABI-safe)",
    )
    replace_once(
        p,
        """      case BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5:
        return "LHDC";""",
        """      case BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5:
        return "LHDC";
      case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE:
        return "aptX Adaptive";""",
        "bt_av.h: CodecNameStr aptX Adaptive",
    )
    replace_once(
        p,
        "  uint8_t media_codec_capabilites[20];",
        "  uint8_t media_codec_capabilites[AVDT_CODEC_SIZE];",
        "bt_av.h: media_codec_capabilites uses AVDT_CODEC_SIZE",
    )


def patch_a2dp_constants_h(bt_root: Path) -> None:
    p = bt_root / "system/stack/include/a2dp_constants.h"
    replace_once(
        p,
        "#define AVDT_CODEC_SIZE 20",
        "#define AVDT_CODEC_SIZE 48",
        "a2dp_constants.h: raise AVDT_CODEC_SIZE to 48 for 42-byte aptX Adaptive CIE",
    )
    replace_once(
        p,
        """static constexpr uint16_t kLhdcV5CompanyId = 0x053A;""",
        """static constexpr uint16_t kLhdcV5CompanyId = 0x053A;
static constexpr uint16_t kAptxAdaptiveCompanyId = 0x00D7;""",
        "a2dp_constants.h: kAptxAdaptiveCompanyId",
    )
    replace_once(
        p,
        """static constexpr uint16_t kLhdcV5CodecId = 0x4C35;""",
        """static constexpr uint16_t kLhdcV5CodecId = 0x4C35;
static constexpr uint16_t kAptxAdaptiveCodecId = 0x00AD;""",
        "a2dp_constants.h: kAptxAdaptiveCodecId",
    )
    replace_once(
        p,
        """  LHDCV5 = VendorCodecId(kLhdcV5CompanyId, kLhdcV5CodecId),
};""",
        """  LHDCV5 = VendorCodecId(kLhdcV5CompanyId, kLhdcV5CodecId),
  APTX_ADAPTIVE = VendorCodecId(kAptxAdaptiveCompanyId, kAptxAdaptiveCodecId),
};""",
        "a2dp_constants.h: CodecId::APTX_ADAPTIVE",
    )


def patch_a2dp_vendor_cc(bt_root: Path) -> None:
    p = bt_root / "system/stack/a2dp/a2dp_vendor.cc"
    replace_once(
        p,
        """#include "stack/include/a2dp_vendor_aptx_hd.h"
#include "stack/include/a2dp_vendor_aptx_hd_constants.h\"""",
        """#include "stack/include/a2dp_vendor_aptx_adaptive.h"
#include "stack/include/a2dp_vendor_aptx_adaptive_constants.h"
#include "stack/include/a2dp_vendor_aptx_hd.h"
#include "stack/include/a2dp_vendor_aptx_hd_constants.h\"""",
        "a2dp_vendor.cc: include aptx_adaptive headers",
    )
    replace_all(
        p,
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID &&
      codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_IsCodecValidAptxHd(p_codec_info);
  }""",
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID &&
      codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_IsCodecValidAptxHd(p_codec_info);
  }

  // Check for aptX-Adaptive
  if (vendor_id == A2DP_APTX_ADAPTIVE_VENDOR_ID &&
      codec_id == A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH) {
    return A2DP_IsCodecValidAptxAdaptive(p_codec_info);
  }""",
        "a2dp_vendor.cc: IsCodecValidAptxAdaptive (source & peer sink)",
        min_count=2,
    )
    replace_once(
        p,
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorUsesRtpHeaderAptxHd(content_protection_enabled, p_codec_info);
  }""",
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorUsesRtpHeaderAptxHd(content_protection_enabled, p_codec_info);
  }

  // Check for aptX-Adaptive
  if (vendor_id == A2DP_APTX_ADAPTIVE_VENDOR_ID &&
      codec_id == A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorUsesRtpHeaderAptxAdaptive(content_protection_enabled, p_codec_info);
  }""",
        "a2dp_vendor.cc: UsesRtpHeader",
    )
    replace_once(
        p,
        """  // Check for aptX-HD
  if (vendor_id_a == A2DP_APTX_HD_VENDOR_ID && codec_id_a == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorCodecTypeEqualsAptxHd(p_codec_info_a, p_codec_info_b);
  }""",
        """  // Check for aptX-HD
  if (vendor_id_a == A2DP_APTX_HD_VENDOR_ID && codec_id_a == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorCodecTypeEqualsAptxHd(p_codec_info_a, p_codec_info_b);
  }

  // Check for aptX-Adaptive
  if (vendor_id_a == A2DP_APTX_ADAPTIVE_VENDOR_ID &&
      codec_id_a == A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorCodecTypeEqualsAptxAdaptive(p_codec_info_a, p_codec_info_b);
  }""",
        "a2dp_vendor.cc: CodecTypeEquals",
    )
    replace_once(
        p,
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorBuildCodecHeaderAptxHd(p_codec_info, p_buf, frames_per_packet);
  }""",
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorBuildCodecHeaderAptxHd(p_codec_info, p_buf, frames_per_packet);
  }

  // Check for aptX-Adaptive
  if (vendor_id == A2DP_APTX_ADAPTIVE_VENDOR_ID &&
      codec_id == A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorBuildCodecHeaderAptxAdaptive(p_codec_info, p_buf, frames_per_packet);
  }""",
        "a2dp_vendor.cc: BuildCodecHeader",
    )
    replace_once(
        p,
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorGetEncoderInterfaceAptxHd(p_codec_info);
  }""",
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorGetEncoderInterfaceAptxHd(p_codec_info);
  }

  // Check for aptX-Adaptive
  if (vendor_id == A2DP_APTX_ADAPTIVE_VENDOR_ID &&
      codec_id == A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorGetEncoderInterfaceAptxAdaptive(p_codec_info);
  }""",
        "a2dp_vendor.cc: GetEncoderInterface",
    )
    replace_once(
        p,
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorAdjustCodecAptxHd(p_codec_info);
  }""",
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorAdjustCodecAptxHd(p_codec_info);
  }

  // Check for aptX-Adaptive
  if (vendor_id == A2DP_APTX_ADAPTIVE_VENDOR_ID &&
      codec_id == A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorAdjustCodecAptxAdaptive(p_codec_info);
  }""",
        "a2dp_vendor.cc: AdjustCodec",
    )
    replace_once(
        p,
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_HD;
  }""",
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_HD;
  }

  // Check for aptX-Adaptive
  if (vendor_id == A2DP_APTX_ADAPTIVE_VENDOR_ID &&
      codec_id == A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH) {
    return BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE;
  }""",
        "a2dp_vendor.cc: SourceCodecIndex",
    )
    replace_once(
        p,
        """    case BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5:
      return A2DP_VendorInitCodecConfigLhdcV5(p_cfg);""",
        """    case BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5:
      return A2DP_VendorInitCodecConfigLhdcV5(p_cfg);
    case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE:
      return A2DP_VendorInitCodecConfigAptxAdaptive(p_cfg);""",
        "a2dp_vendor.cc: InitCodecConfig",
    )
    replace_once(
        p,
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorCodecInfoStringAptxHd(p_codec_info);
  }""",
        """  // Check for aptX-HD
  if (vendor_id == A2DP_APTX_HD_VENDOR_ID && codec_id == A2DP_APTX_HD_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorCodecInfoStringAptxHd(p_codec_info);
  }

  // Check for aptX-Adaptive
  if (vendor_id == A2DP_APTX_ADAPTIVE_VENDOR_ID &&
      codec_id == A2DP_APTX_ADAPTIVE_CODEC_ID_BLUETOOTH) {
    return A2DP_VendorCodecInfoStringAptxAdaptive(p_codec_info);
  }""",
        "a2dp_vendor.cc: CodecInfoString",
    )


def patch_a2dp_codec_config_cc(bt_root: Path) -> None:
    p = bt_root / "system/stack/a2dp/a2dp_codec_config.cc"
    replace_once(
        p,
        """#include "stack/include/a2dp_vendor_aptx_hd_constants.h\"""",
        """#include "stack/include/a2dp_vendor_aptx_adaptive_constants.h"
#include "stack/include/a2dp_vendor_aptx_hd_constants.h\"""",
        "a2dp_codec_config.cc: include constants",
    )
    replace_once(
        p,
        """#include "stack/include/a2dp_vendor_aptx_hd.h\"""",
        """#include "stack/include/a2dp_vendor_aptx_adaptive.h"
#include "stack/include/a2dp_vendor_aptx_hd.h\"""",
        "a2dp_codec_config.cc: include header",
    )
    replace_once(
        p,
        """    case CodecId::APTX_HD:
      return "APTX_HD";""",
        """    case CodecId::APTX_HD:
      return "APTX_HD";
    case CodecId::APTX_ADAPTIVE:
      return "APTX_ADAPTIVE";""",
        "a2dp_codec_config.cc: CodecIdToString",
    )
    replace_once(
        p,
        """    case BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5:
      codec_config = new A2dpCodecConfigLhdcV5Source(codec_priority);
      break;""",
        """    case BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5:
      codec_config = new A2dpCodecConfigLhdcV5Source(codec_priority);
      break;
    case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE:
      codec_config = new A2dpCodecConfigAptxAdaptive(codec_priority);
      break;""",
        "a2dp_codec_config.cc: createCodec",
    )
    replace_once(
        p,
        """    case CodecId::LHDCV5:
      return "LHDCv5";""",
        """    case CodecId::LHDCV5:
      return "LHDCv5";
    case CodecId::APTX_ADAPTIVE:
      return "aptX Adaptive";""",
        "a2dp_codec_config.cc: A2DP_CodecName",
    )
    replace_once(
        p,
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorCodecEqualsLhdcV5(p_codec_info_a, p_codec_info_b);""",
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorCodecEqualsLhdcV5(p_codec_info_a, p_codec_info_b);
    case bluetooth::a2dp::CodecId::APTX_ADAPTIVE:
      return A2DP_VendorCodecEqualsAptxAdaptive(p_codec_info_a, p_codec_info_b);""",
        "a2dp_codec_config.cc: A2DP_CodecEquals",
    )
    replace_once(
        p,
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorGetTrackSampleRateLhdcV5(p_codec_info);""",
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorGetTrackSampleRateLhdcV5(p_codec_info);
    case bluetooth::a2dp::CodecId::APTX_ADAPTIVE:
      return A2DP_VendorGetTrackSampleRateAptxAdaptive(p_codec_info);""",
        "a2dp_codec_config.cc: A2DP_GetTrackSampleRate",
    )
    replace_once(
        p,
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorGetTrackBitsPerSampleLhdcV5(p_codec_info);""",
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorGetTrackBitsPerSampleLhdcV5(p_codec_info);
    case bluetooth::a2dp::CodecId::APTX_ADAPTIVE:
      return A2DP_VendorGetTrackBitsPerSampleAptxAdaptive(p_codec_info);""",
        "a2dp_codec_config.cc: A2DP_GetTrackBitsPerSample",
    )
    replace_once(
        p,
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorGetTrackChannelCountLhdcV5(p_codec_info);""",
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorGetTrackChannelCountLhdcV5(p_codec_info);
    case bluetooth::a2dp::CodecId::APTX_ADAPTIVE:
      return A2DP_VendorGetTrackChannelCountAptxAdaptive(p_codec_info);""",
        "a2dp_codec_config.cc: A2DP_GetTrackChannelCount",
    )
    replace_once(
        p,
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorGetPacketTimestampLhdcV5(p_codec_info, p_data, p_timestamp);""",
        """    case bluetooth::a2dp::CodecId::LHDCV5:
      return A2DP_VendorGetPacketTimestampLhdcV5(p_codec_info, p_data, p_timestamp);
    case bluetooth::a2dp::CodecId::APTX_ADAPTIVE:
      return A2DP_VendorGetPacketTimestampAptxAdaptive(p_codec_info, p_data, p_timestamp);""",
        "a2dp_codec_config.cc: A2DP_GetPacketTimestamp",
    )
    replace_once(
        p,
        """    if (!com_android_bluetooth_flags_lhdc_codec_support() &&
        codec_index == BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5) {
      codec_priority = BTAV_A2DP_CODEC_PRIORITY_DISABLED;
      log::info("LHDCv5 codec disabled");
    }""",
        """    if (!com_android_bluetooth_flags_lhdc_codec_support() &&
        codec_index == BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5) {
      codec_priority = BTAV_A2DP_CODEC_PRIORITY_DISABLED;
      log::info("LHDCv5 codec disabled");
    }

    // Prioritize aptX Adaptive (R2.2 Lossless) above LDAC/LHDC/aptX-HD when
    // stock Bluetooth.apk does not supply an explicit priority for index 8.
    if (codec_index == BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE &&
        codec_priority == BTAV_A2DP_CODEC_PRIORITY_DEFAULT) {
      if (osi_property_get_bool("persist.bluetooth.aptx_adaptive.disabled", false)) {
        codec_priority = BTAV_A2DP_CODEC_PRIORITY_DISABLED;
      } else {
        codec_priority = static_cast<btav_a2dp_codec_priority_t>(8001);
      }
      log::info("aptX Adaptive default priority set to {}", static_cast<int>(codec_priority));
    }""",
        "a2dp_codec_config.cc: default priority for aptX Adaptive",
    )
    replace_once(
        p,
        """    case BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5:
      return "LHDCv5";""",
        """    case BTAV_A2DP_CODEC_INDEX_SOURCE_LHDCV5:
      return "LHDCv5";
    case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE:
      return "aptX Adaptive";""",
        "a2dp_codec_config.cc: A2DP_CodecIndexStr",
    )


def patch_codec_status_aidl_cc(bt_root: Path) -> None:
    p = bt_root / "system/audio_hal_interface/aidl/a2dp/codec_status_aidl.cc"
    replace_once(
        p,
        """#include "stack/include/a2dp_vendor_aptx_hd_constants.h\"""",
        """#include "osi/include/properties.h"
#include "stack/include/a2dp_vendor_aptx_adaptive.h"
#include "stack/include/a2dp_vendor_aptx_adaptive_constants.h"
#include "stack/include/a2dp_vendor_aptx_hd_constants.h\"""",
        "codec_status_aidl.cc: includes",
    )
    replace_once(
        p,
        """using ::aidl::android::hardware::bluetooth::audio::AptxCapabilities;
using ::aidl::android::hardware::bluetooth::audio::AptxConfiguration;""",
        """using ::aidl::android::hardware::bluetooth::audio::AptxAdaptiveCapabilities;
using ::aidl::android::hardware::bluetooth::audio::AptxAdaptiveChannelMode;
using ::aidl::android::hardware::bluetooth::audio::AptxAdaptiveConfiguration;
using ::aidl::android::hardware::bluetooth::audio::AptxAdaptiveInputMode;
using ::aidl::android::hardware::bluetooth::audio::AptxCapabilities;
using ::aidl::android::hardware::bluetooth::audio::AptxConfiguration;
using ::aidl::android::hardware::bluetooth::audio::AptxMode;""",
        "codec_status_aidl.cc: AIDL AptxAdaptive using declarations",
    )
    replace_once(
        p,
        """bool aptx_offloading_capability_match(const AptxCapabilities& aptx_capability,
                                      const AptxConfiguration& aptx_config) {""",
        """static AptxAdaptiveChannelMode AptxAdaptiveCodecToHalChannelMode(
        const btav_a2dp_codec_config_t& a2dp_codec_config) {
  switch (a2dp_codec_config.channel_mode) {
    case BTAV_A2DP_CODEC_CHANNEL_MODE_MONO:
      return AptxAdaptiveChannelMode::MONO;
    case BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO:
      return AptxAdaptiveChannelMode::JOINT_STEREO;
    default:
      return AptxAdaptiveChannelMode::UNKNOWN;
  }
}

bool aptx_adaptive_offloading_capability_match(
        const AptxAdaptiveCapabilities& cap, const AptxAdaptiveConfiguration& cfg) {
  if (!ContainedInVector(cap.channelMode, cfg.channelMode) ||
      !ContainedInVector(cap.bitsPerSample, cfg.bitsPerSample) ||
      !ContainedInVector(cap.sampleRateHz, cfg.sampleRateHz)) {
    log::warn("aptX-Adaptive offload mismatch codec={} capability={}", cfg.toString(),
              cap.toString());
    return false;
  }
  log::info("offloading aptX-Adaptive codec={} capability={}", cfg.toString(), cap.toString());
  return true;
}

bool aptx_offloading_capability_match(const AptxCapabilities& aptx_capability,
                                      const AptxConfiguration& aptx_config) {""",
        "codec_status_aidl.cc: aptx_adaptive_offloading_capability_match",
    )
    replace_once(
        p,
        """      case CodecType::APTX_HD: {
        auto aptx_capability = codec_capability.capabilities
                                       .get<CodecCapabilities::Capabilities::aptxCapabilities>();
        auto aptx_config = codec_config.config.get<CodecConfiguration::CodecSpecific::aptxConfig>();
        return aptx_offloading_capability_match(aptx_capability, aptx_config);
      }""",
        """      case CodecType::APTX_HD: {
        auto aptx_capability = codec_capability.capabilities
                                       .get<CodecCapabilities::Capabilities::aptxCapabilities>();
        auto aptx_config = codec_config.config.get<CodecConfiguration::CodecSpecific::aptxConfig>();
        return aptx_offloading_capability_match(aptx_capability, aptx_config);
      }
      case CodecType::APTX_ADAPTIVE: {
        auto aptx_adaptive_capability =
                codec_capability.capabilities
                        .get<CodecCapabilities::Capabilities::aptxAdaptiveCapabilities>();
        auto aptx_adaptive_config =
                codec_config.config
                        .get<CodecConfiguration::CodecSpecific::aptxAdaptiveConfig>();
        return aptx_adaptive_offloading_capability_match(aptx_adaptive_capability,
                                                         aptx_adaptive_config);
      }""",
        "codec_status_aidl.cc: IsCodecOffloadingEnabled APTX_ADAPTIVE",
    )
    replace_once(
        p,
        """  codec_config->config.set<CodecConfiguration::CodecSpecific::aptxConfig>(aptx_config);
  return true;
}""",
        """  codec_config->config.set<CodecConfiguration::CodecSpecific::aptxConfig>(aptx_config);
  return true;
}

bool A2dpAptxAdaptiveToHalConfig(const ahal_codec_configuration& config,
                                 CodecConfiguration* codec_config) {
  if (config.codec_config.codec_type != BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE) {
    return false;
  }

  tA2DP_APTX_ADAPTIVE_CIE adaptive_cie;
  if (!A2DP_GetAptxAdaptiveCIE(config.codec_specific_information_elements, &adaptive_cie)) {
    log::error("Unable to parse aptX-Adaptive CIE from OTA config");
    return false;
  }

  codec_config->codecType = CodecType::APTX_ADAPTIVE;
  AptxAdaptiveConfiguration aptx_adaptive_config = {};
  aptx_adaptive_config.sampleRateHz = A2dpCodecToHalSampleRate(config.codec_config);
  if (aptx_adaptive_config.sampleRateHz <= 0) {
    log::error("Unknown aptX-Adaptive sample_rate={}", config.codec_config.sample_rate);
    return false;
  }

  aptx_adaptive_config.bitsPerSample = A2dpCodecToHalBitsPerSample(config.codec_config);
  if (aptx_adaptive_config.bitsPerSample <= 0) {
    aptx_adaptive_config.bitsPerSample = 24;
  }

  aptx_adaptive_config.channelMode = AptxAdaptiveCodecToHalChannelMode(config.codec_config);
  if (aptx_adaptive_config.channelMode == AptxAdaptiveChannelMode::UNKNOWN) {
    log::error("Unknown aptX-Adaptive channel_mode={}", config.codec_config.channel_mode);
    return false;
  }

  // Default to HIGH_QUALITY (required by QTI AIDL V3 HAL & aptX Lossless R2.2)
  aptx_adaptive_config.aptxMode = AptxMode::HIGH_QUALITY;
  if (config.codec_config.codec_specific_1 == APTX_ADAPTIVE_MODE_LL) {
    aptx_adaptive_config.aptxMode = AptxMode::LOW_LATENCY;
  } else if (config.codec_config.codec_specific_1 == APTX_ADAPTIVE_MODE_ULL) {
    aptx_adaptive_config.aptxMode = AptxMode::ULTRA_LOW_LATENCY;
  }

  // Matches Qualcomm qti_codec_status.cc & vendor btaudio_offload_if.so expectations
  aptx_adaptive_config.sinkBufferingMs.minLowLatency = 20;
  aptx_adaptive_config.sinkBufferingMs.maxLowLatency = 50;
  aptx_adaptive_config.sinkBufferingMs.minHighQuality = 20;
  aptx_adaptive_config.sinkBufferingMs.maxHighQuality = 50;
  aptx_adaptive_config.sinkBufferingMs.minTws = 20;
  aptx_adaptive_config.sinkBufferingMs.maxTws = 50;
  aptx_adaptive_config.ttp.lowLowLatency =
          static_cast<int8_t>(adaptive_cie.aptx_data.ttp_ll_0 - 128);
  aptx_adaptive_config.ttp.highLowLatency =
          static_cast<int8_t>(adaptive_cie.aptx_data.ttp_ll_1 - 128);
  aptx_adaptive_config.ttp.lowHighQuality =
          static_cast<int8_t>(adaptive_cie.aptx_data.ttp_hq_0 - 128);
  aptx_adaptive_config.ttp.highHighQuality =
          static_cast<int8_t>(adaptive_cie.aptx_data.ttp_hq_1 - 128);
  aptx_adaptive_config.ttp.lowTws =
          static_cast<int8_t>(adaptive_cie.aptx_data.ttp_tws_0 - 128);
  aptx_adaptive_config.ttp.highTws =
          static_cast<int8_t>(adaptive_cie.aptx_data.ttp_tws_1 - 128);
  aptx_adaptive_config.inputMode = AptxAdaptiveInputMode::STEREO;
  aptx_adaptive_config.inputFadeDurationMs = 0xff;
  using StreamByte = decltype(aptx_adaptive_config.aptxAdaptiveConfigStream)::value_type;
  aptx_adaptive_config.aptxAdaptiveConfigStream = {
          static_cast<StreamByte>(adaptive_cie.aptx_data.cap_ext_ver_num),
          static_cast<StreamByte>(adaptive_cie.aptx_data.aptx_adaptive_sup_features & 0x000000FF),
          static_cast<StreamByte>((adaptive_cie.aptx_data.aptx_adaptive_sup_features & 0x0000FF00) >>
                                  8),
          static_cast<StreamByte>((adaptive_cie.aptx_data.aptx_adaptive_sup_features & 0x00FF0000) >>
                                  16),
          static_cast<StreamByte>((adaptive_cie.aptx_data.aptx_adaptive_sup_features & 0xFF000000) >>
                                  24),
          static_cast<StreamByte>(adaptive_cie.aptx_data.first_setup_pref),
          static_cast<StreamByte>(adaptive_cie.aptx_data.second_setup_pref),
          static_cast<StreamByte>(adaptive_cie.aptx_data.third_setup_pref),
          static_cast<StreamByte>(adaptive_cie.aptx_data.fourth_setup_pref),
          static_cast<StreamByte>(adaptive_cie.aptx_data.eoc0),
          static_cast<StreamByte>(adaptive_cie.aptx_data.eoc1),
  };

  log::info("Configured AIDL aptX-Adaptive: sr={}Hz bps={} mode={} features=0x{:08x}",
            aptx_adaptive_config.sampleRateHz, aptx_adaptive_config.bitsPerSample,
            toString(aptx_adaptive_config.aptxMode),
            adaptive_cie.aptx_data.aptx_adaptive_sup_features);

  codec_config->config.set<CodecConfiguration::CodecSpecific::aptxAdaptiveConfig>(
          aptx_adaptive_config);
  return true;
}""",
        "codec_status_aidl.cc: A2dpAptxAdaptiveToHalConfig",
    )
    replace_once(
        p,
        """      case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_HD:
        codec_type_set.insert(CodecType::APTX_HD);
        break;""",
        """      case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_HD:
        codec_type_set.insert(CodecType::APTX_HD);
        break;
      case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE:
        codec_type_set.insert(CodecType::APTX_ADAPTIVE);
        break;""",
        "codec_status_aidl.cc: UpdateOffloadingCapabilities switch case",
    )
    replace_once(
        p,
        """  offloading_preference.clear();
  for (auto capability : audio_hal_capabilities) {""",
        """  // Auto-enable APTX_ADAPTIVE offload when advertised by vendor HAL, even if stock
  // Bluetooth.apk does not include index 8 in framework_preference.
  if (!osi_property_get_bool("persist.bluetooth.aptx_adaptive.disabled", false)) {
    codec_type_set.insert(CodecType::APTX_ADAPTIVE);
  }

  offloading_preference.clear();
  for (auto capability : audio_hal_capabilities) {""",
        "codec_status_aidl.cc: auto-enable APTX_ADAPTIVE offload",
    )
    replace_once(
        p,
        """    case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX:
    case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_HD:
      return A2dpAptxToHalConfig(config, codec_configuration) &&
             IsCodecOffloadingEnabled(*codec_configuration);""",
        """    case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX:
    case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_HD:
      return A2dpAptxToHalConfig(config, codec_configuration) &&
             IsCodecOffloadingEnabled(*codec_configuration);

    case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE:
      return A2dpAptxAdaptiveToHalConfig(config, codec_configuration) &&
             IsCodecOffloadingEnabled(*codec_configuration);""",
        "codec_status_aidl.cc: getHalCodecConfiguration APTX_ADAPTIVE",
    )


def patch_stack_android_bp(bt_root: Path) -> None:
    p = bt_root / "system/stack/Android.bp"
    replace_all(
        p,
        '        "a2dp/a2dp_vendor_aptx_hd_encoder.cc",',
        '        "a2dp/a2dp_vendor_aptx_adaptive.cc",\n        "a2dp/a2dp_vendor_aptx_hd_encoder.cc",',
        "system/stack/Android.bp: add a2dp_vendor_aptx_adaptive.cc",
        min_count=1,
    )


def main() -> None:
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} /path/to/packages/modules/Bluetooth", file=sys.stderr)
        sys.exit(2)

    bt_root = Path(sys.argv[1]).resolve()
    patch_dir = Path(__file__).resolve().parent
    print(f"Applying aptX Adaptive R2.2 Lossless patch to: {bt_root}")

    # Copy new aptX Adaptive source/header files
    copies = [
        ("a2dp_vendor_aptx_adaptive_constants.h", "system/stack/include/a2dp_vendor_aptx_adaptive_constants.h"),
        ("a2dp_vendor_aptx_adaptive.h", "system/stack/include/a2dp_vendor_aptx_adaptive.h"),
        ("a2dp_vendor_aptx_adaptive.cc", "system/stack/a2dp/a2dp_vendor_aptx_adaptive.cc"),
    ]
    for src_name, dst_rel in copies:
        dst = bt_root / dst_rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(patch_dir / src_name, dst)
        print(f"  [COPY] {src_name} -> {dst_rel}")

    patch_bt_av_h(bt_root)
    patch_a2dp_constants_h(bt_root)
    patch_a2dp_vendor_cc(bt_root)
    patch_a2dp_codec_config_cc(bt_root)
    patch_codec_status_aidl_cc(bt_root)
    patch_stack_android_bp(bt_root)

    print("All Bluetooth aptX Adaptive / Lossless patches applied cleanly!")


if __name__ == "__main__":
    main()
