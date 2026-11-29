#!/system/bin/sh
# Cleanup on module uninstall
MODDIR="${0%/*}"
rm -rf "$MODDIR/runtime" "$MODDIR/.boot_count"
