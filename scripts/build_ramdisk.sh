#!/usr/bin/env bash
# 组装 CP3NV1 的 OpenWrt initramfs（cpio.gz）
#   ramdisk = OpenWrt armsr/armv8 rootfs + 原厂 vendor 模块 + 状态页/init overlay
set -euo pipefail

KV="5.4.210-android12-9-g5ba7e78de5c6"
STAGE="${STAGE:-stage}"
OUT="${OUT:-ramdisk.cpio.gz}"
ROOTFS_TAR="${ROOTFS_TAR:-openwrt-rootfs.tar.gz}"
MODDIR="${MODDIR:-modules}"

sudo rm -rf "$STAGE"     # 上一轮是 root 属主
mkdir -p "$STAGE"

echo "== 1. 解 OpenWrt rootfs"
sudo tar -xzf "$ROOTFS_TAR" -C "$STAGE"
sudo chown -R "$(id -u):$(id -g)" "$STAGE"   # 后面要用普通用户编译/写文件

echo "== 2. 放原厂模块到 /lib/modules/$KV 并建 modules.dep"
sudo mkdir -p "$STAGE/lib/modules/$KV"
sudo cp -a "$MODDIR"/*.ko "$STAGE/lib/modules/$KV"/
sudo depmod -b "$STAGE" "$KV" 2>/dev/null || true
echo "   模块数: $(ls "$STAGE/lib/modules/$KV" | grep -c .ko)"

echo "== 3. 编译状态页（静态 aarch64）"
python3 status/gen_font.py
aarch64-linux-gnu-gcc -O2 -Wall -static -o "$STAGE/usr/sbin/screen-status" status/screen_status.c

echo "== 4. 覆盖层"
sudo cp -a overlay/. "$STAGE/"
sudo chmod +x "$STAGE/init" "$STAGE/usr/sbin/screen-status"
[ -d "$STAGE/etc/init.d" ] && sudo chmod +x "$STAGE/etc/init.d/"* || true
sudo mkdir -p "$STAGE/etc/rc.d"
sudo ln -sf ../init.d/screen "$STAGE/etc/rc.d/S99screen" || true
sudo ln -sf ../init.d/modload "$STAGE/etc/rc.d/S10modload" || true

echo "== 5. 打 cpio.gz"
( cd "$STAGE" && sudo find . -print0 | sudo cpio --null -o -H newc --owner=0:0 2>/dev/null | gzip -9 ) > "$OUT"
ls -lh "$OUT"
