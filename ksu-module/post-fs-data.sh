#!/system/bin/sh
# Runs early before audioserver starts:
#  1. Bootloop guard
#  2. Sets Bluetooth codec & offload system properties
#  3. Dynamically patches & bind-mounts vendor audio_policy_configuration.xml

MODDIR="${0%/*}"
LOG="$MODDIR/runtime/boot.log"
mkdir -p "$MODDIR/runtime"
exec >> "$LOG" 2>&1

echo "=== [post-fs-data] $(date) ==="

# 1. Bootloop protection: auto-disable after 3 failed boots
COUNT_FILE="$MODDIR/.boot_count"
COUNT=0
[ -f "$COUNT_FILE" ] && COUNT="$(cat "$COUNT_FILE" 2>/dev/null)"
case "$COUNT" in
  ''|*[!0-9]*) COUNT=0 ;;
esac
COUNT=$((COUNT + 1))
echo "$COUNT" > "$COUNT_FILE"
if [ "$COUNT" -ge 3 ]; then
  echo "BOOTLOOP GUARD TRIGGERED (count=$COUNT) - disabling module!"
  touch "$MODDIR/disable"
  exit 0
fi

# 2. Reset/enable Bluetooth codec & offload properties (never touch Play Integrity props)
if command -v resetprop >/dev/null 2>&1; then
  RP="resetprop"
else
  RP="setprop"
fi

$RP persist.bluetooth.a2dp_offload.cap "sbc-aac-aptx-aptxhd-aptxadaptiver2-ldac-lhdc"
$RP persist.bluetooth.aptx_lossless.enabled "true"
$RP persist.bluetooth.aptx_adaptive.disabled "false"
$RP persist.bluetooth.opus.enabled "true"
$RP persist.bluetooth.a2dp_aac.vbr_supported "true"
$RP bluetooth.hfp.swb.supported "true"
$RP persist.bluetooth.leaudio.bypass_allow_list "true"
$RP persist.bluetooth.leaudio.toggle_visible "true"
echo "Applied Bluetooth codec properties."

# 3. Dynamically patch & bind-mount audio_policy_configuration.xml
ORIG_XML="/vendor/etc/audio/sku_cliffs/audio_policy_configuration.xml"
if [ ! -f "$ORIG_XML" ]; then
  ORIG_XML="/vendor/etc/audio_policy_configuration.xml"
fi

if [ -f "$ORIG_XML" ]; then
  PATCHED_XML="$MODDIR/runtime/audio_policy_configuration.xml"
  cp -f "$ORIG_XML" "$PATCHED_XML"

  # Add AUDIO_FORMAT_APTX_ADAPTIVE and AUDIO_FORMAT_LHDC to A2DP encodedFormats if missing
  if ! grep -q "AUDIO_FORMAT_APTX_ADAPTIVE" "$PATCHED_XML"; then
    sed -i 's/AUDIO_FORMAT_APTX_HD AUDIO_FORMAT_LDAC/AUDIO_FORMAT_APTX_HD AUDIO_FORMAT_APTX_ADAPTIVE AUDIO_FORMAT_LDAC AUDIO_FORMAT_LHDC/g' "$PATCHED_XML"
  fi

  # Surgically expand BT A2DP devicePort samplingRates only (never touch unrelated ports)
  awk '
    /<devicePort[^>]*BT A2DP/ { in_a2dp=1 }
    in_a2dp && /samplingRates="48000"/ {
      sub(/samplingRates="48000"/, "samplingRates=\"44100 48000 96000\"")
    }
    in_a2dp && /<\/devicePort>/ { in_a2dp=0 }
    { print }
  ' "$PATCHED_XML" > "$PATCHED_XML.tmp" && mv -f "$PATCHED_XML.tmp" "$PATCHED_XML"

  chmod 0644 "$PATCHED_XML"
  chcon --reference="$ORIG_XML" "$PATCHED_XML" 2>/dev/null || chcon u:object_r:vendor_configs_file:s0 "$PATCHED_XML" 2>/dev/null
  mount --bind "$PATCHED_XML" "$ORIG_XML"
  echo "Bind-mounted patched audio policy onto $ORIG_XML (rc=$?)"
else
  echo "WARNING: audio_policy_configuration.xml not found"
fi
