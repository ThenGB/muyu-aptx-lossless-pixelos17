# muyu-aptx-lossless-pixelos17

Qualcomm **aptX Adaptive (R2.1 / R2.2 Lossless)** A2DP Hardware Offload + Bluetooth Codec Optimizer & Settings UI for **Xiaomi Pad 7 Pro (`muyu`, SM8635)** running **PixelOS 17 (Android 17)**.

## Components

1. **Bluetooth Native Patch (`patches/bluetooth/`)**
   - Ports Qualcomm's 42-byte aptX Adaptive R2.1 / R2.2 Lossless AVDTP CIE negotiation (`A2dpCodecConfigAptxAdaptive`, `AVDT_CODEC_SIZE=48`) and AIDL V3 `AptxAdaptiveConfiguration` offload bridge (`codec_status_aidl.cc`) onto `PixelOS-AOSP/android_packages_modules_Bluetooth` (`seventeen`).
   - Reclaims 1 slot from `BTAV_A2DP_CODEC_INDEX_SOURCE_EXT_MIN..EXT_MAX` (`BTAV_A2DP_CODEC_INDEX_SOURCE_APTX_ADAPTIVE = 8`, keeping `SINK_MIN = 12`) for 100% ABI compatibility with the stock signed `Bluetooth.apk`.

2. **KernelSU Module (`ksu-module/`)**
   - Bootloop-guarded bind-mount of patched `libbluetooth_jni.so` onto `/apex/com.android.bt/lib64/libbluetooth_jni.so` after `apexd` mounts the APEX.
   - Surgically patches & bind-mounts `/vendor/etc/audio/sku_cliffs/audio_policy_configuration.xml` to advertise `AUDIO_FORMAT_APTX_ADAPTIVE`, `AUDIO_FORMAT_LHDC`, and `44100 / 48000 / 96000 Hz` on BT A2DP ports.
   - Enables Opus, AAC VBR, HFP SWB, and LE Audio allowlist bypass without touching Play Integrity props.

3. **LSPosed Settings UI (`lsposed-ui/` → `BtLosslessUI.apk`)**
   - Real-time active codec badge in the Bluetooth device list (`aptX Lossless`, `aptX Adaptive`, `LDAC`, `LHDC V5`, `LC3`, `aptX HD`, `aptX`, `AAC`, `SBC`).
   - Dedicated per-device **aptX Lossless** toggle alongside **LE Audio (LC3)** & **HD Audio** inside Bluetooth device details (including dual-mode earbuds such as EarFun Air Pro 4+).
