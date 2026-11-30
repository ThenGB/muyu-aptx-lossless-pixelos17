#!/system/bin/sh
# Runs after apexd mounts /apex/com.android.bt:
#  1. Waits for /apex/com.android.bt/lib64/libbluetooth_jni.so
#  2. Bind-mounts our aptX Adaptive / Lossless patched libbluetooth_jni.so
#  3. Restarts com.android.bluetooth once ONLY if it started before the mount
#  4. Clears bootloop guard once sys.boot_completed=1

MODDIR="${0%/*}"
LOG="$MODDIR/runtime/boot.log"
mkdir -p "$MODDIR/runtime"
exec >> "$LOG" 2>&1

echo "=== [service] $(date) ==="

SRC_LIB="$MODDIR/bin/libbluetooth_jni.so"
DST_LIB="/apex/com.android.bt/lib64/libbluetooth_jni.so"

if [ ! -f "$SRC_LIB" ]; then
  echo "ERROR: $SRC_LIB missing!"
  exit 1
fi

# Wait up to 45s for apexd to mount /apex/com.android.bt
TRIES=0
while [ ! -f "$DST_LIB" ] && [ "$TRIES" -lt 225 ]; do
  sleep 0.2
  TRIES=$((TRIES + 1))
done

if [ ! -f "$DST_LIB" ]; then
  echo "ERROR: $DST_LIB did not appear after waiting"
  exit 1
fi

# Copy into runtime dir with exact matching SELinux label before bind-mounting
RT_LIB="$MODDIR/runtime/libbluetooth_jni.so"
cp -f "$SRC_LIB" "$RT_LIB"
chmod 0644 "$RT_LIB"
chcon --reference="$DST_LIB" "$RT_LIB" 2>/dev/null || chcon u:object_r:system_lib_file:s0 "$RT_LIB" 2>/dev/null

# Helper to bind-mount into a specific mount namespace (PID 1 and zygote64/zygote)
bind_in_ns() {
  TARGET_PID="$1"
  if [ "$TARGET_PID" = "1" ]; then
    if ! grep -q " $DST_LIB " /proc/1/mounts 2>/dev/null; then
      mount --bind "$RT_LIB" "$DST_LIB"
      echo "Bind-mounted in pid=1 -> $DST_LIB (rc=$?)"
    fi
  elif [ -n "$TARGET_PID" ] && [ -d "/proc/$TARGET_PID" ]; then
    if ! grep -q " $DST_LIB " "/proc/$TARGET_PID/mounts" 2>/dev/null; then
      nsenter -t "$TARGET_PID" -m -- mount --bind "$RT_LIB" "$DST_LIB"
      echo "Bind-mounted in pid=$TARGET_PID -> $DST_LIB (rc=$?)"
    fi
  fi
}

# Bind-mount in global namespace (PID 1) and any running zygote namespaces
bind_in_ns 1
for ZPID in $(pidof zygote64 zygote 2>/dev/null); do
  bind_in_ns "$ZPID"
done

# Wait for boot_completed and clear bootloop counter
BOOT_WAIT=0
while [ "$(getprop sys.boot_completed)" != "1" ] && [ "$BOOT_WAIT" -lt 120 ]; do
  sleep 1
  BOOT_WAIT=$((BOOT_WAIT + 1))
done

# Ensure zygote64 has the mount (in case zygote started after the initial loop)
for ZPID in $(pidof zygote64 zygote 2>/dev/null); do
  bind_in_ns "$ZPID"
done

if [ "$(getprop sys.boot_completed)" = "1" ]; then
  rm -f "$MODDIR/.boot_count"
  echo "Boot completed cleanly; cleared bootloop guard."
fi

# Verify whether com.android.bluetooth loaded our patched library inode
SRC_INO="$(stat -c %i "$RT_LIB" 2>/dev/null)"
BT_PID="$(pidof com.android.bluetooth 2>/dev/null)"
if [ -n "$BT_PID" ] && [ -n "$SRC_INO" ]; then
  MAPPED_INO="$(awk '/libbluetooth_jni\.so/{print $5; exit}' /proc/"$BT_PID"/maps 2>/dev/null)"
  echo "com.android.bluetooth pid=$BT_PID mapped_ino=$MAPPED_INO patched_ino=$SRC_INO"
  if [ "$MAPPED_INO" != "$SRC_INO" ]; then
    echo "Bluetooth started before bind-mount; restarting com.android.bluetooth once..."
    kill "$BT_PID" 2>/dev/null
    sleep 3
    NEW_PID="$(pidof com.android.bluetooth 2>/dev/null)"
    NEW_INO="$(awk '/libbluetooth_jni\.so/{print $5; exit}' /proc/"$NEW_PID"/maps 2>/dev/null)"
    echo "New com.android.bluetooth pid=$NEW_PID mapped_ino=$NEW_INO"
  fi
fi
