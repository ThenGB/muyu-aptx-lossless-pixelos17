#!/system/bin/sh
# KernelSU / Magisk module installer for muyu aptX Lossless (PixelOS 17)

SKIPUNZIP=0

ui_print "========================================="
ui_print " muyu aptX Lossless & Codec Optimizer"
ui_print " Target: Xiaomi Pad 7 Pro (PixelOS 17)"
ui_print "========================================="

ABI="$(getprop ro.product.cpu.abi)"
if [ "$ABI" != "arm64-v8a" ]; then
  abort "! Unsupported ABI: $ABI (arm64-v8a required)"
fi

API="$(getprop ro.build.version.sdk)"
ui_print "- Detected SDK: $API, Device: $(getprop ro.product.device)"

if [ ! -f "$MODPATH/bin/libbluetooth_jni.so" ]; then
  abort "! Missing patched bin/libbluetooth_jni.so inside module zip"
fi

chmod 0755 "$MODPATH/post-fs-data.sh" "$MODPATH/service.sh" "$MODPATH/uninstall.sh" 2>/dev/null
chmod 0644 "$MODPATH/bin/libbluetooth_jni.so"
mkdir -p "$MODPATH/runtime"
rm -f "$MODPATH/.boot_count" "$MODPATH/runtime/mount.log"

ui_print "- Installed patched libbluetooth_jni.so ($(wc -c < "$MODPATH/bin/libbluetooth_jni.so") bytes)"
ui_print "- Bootloop guard armed (auto-disables after 3 incomplete boots)"
ui_print "- Reboot to activate aptX Adaptive / aptX Lossless offload!"
