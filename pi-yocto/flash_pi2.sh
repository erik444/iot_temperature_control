#!/bin/bash
# Flash the Phase 3 image to the Pi2 SD card.
# Usage: sudo bash flash_pi2.sh <disk number> [image.wic]   (example: sudo bash flash_pi2.sh 4)
#
# Problem: macOS (diskarbitrationd + fskit) auto-mounts the FAT boot partition
# about 3 s after it sees a partition table. Spotlight and fseventsd then write
# .Spotlight-V100 and .fseventsd to the card. A mount during the dd write corrupts the card.
#
# Methods that did NOT work (tested 2026-12-01):
#   - DKAutoMountDisable + killall diskarbitrationd: SIP blocks the kill.
#   - A guard loop that unmounts every 0.2 s: macOS writes before the unmount completes.
#   - An /etc/fstab line "LABEL=boot none msdos rw,noauto": macOS mounted the card anyway.
#
# Method in this script:
#   1. Erase the partition table (block 0). macOS then sees no partitions.
#   2. Write blocks 1..end. Compare blocks 1..end. No mount can occur during this step.
#   3. Write block 0 and compare block 0. The FAT partition starts at 4 MiB,
#      so a FAT mount never changes block 0.
#   4. macOS can mount the card now. Its writes are normal file changes to a complete,
#      verified file system. They do not harm the boot.
#   5. Check the FAT file system (read-only), then eject.
set -euo pipefail

N="${1:?Give the disk number from 'diskutil list external physical'}"
# Use the image in argument 2. Else use the newest timestamped image.
# Do not use the untimestamped .wic. It is an old Phase 2 image.
HOME_DIR="$HOME"
[ -n "${SUDO_USER:-}" ] && HOME_DIR="/Users/$SUDO_USER"
IMG_DIR="$HOME_DIR/Documents/MyLearningProjects/home-iot-yocto/pi-yocto/images"
IMG="${2:-$(ls -t "$IMG_DIR"/core-image-minimal-raspberrypi2.rootfs-*.wic | head -1)}"
[ -f "$IMG" ] || { echo "Image not found: $IMG"; exit 1; }
[ "$(id -u)" -eq 0 ] || { echo "Run with sudo."; exit 1; }

DISK="/dev/disk$N"
RDISK="/dev/rdisk$N"
BS=4194304   # 4 MiB. Block 0 holds the partition table (MBR). The FAT partition starts at block 1.
SIZE=$(stat -f %z "$IMG")
REST=$((SIZE - BS))

diskutil info "$DISK" | grep -E "Device / Media Name|Disk Size|Removable Media|Device Location"
diskutil info "$DISK" | grep -q "Removable Media:.*Removable" || { echo "disk$N is not removable. Stop."; exit 1; }
echo "Image: $(basename "$IMG")"
read -r -p "Is disk$N the Pi2 SD card? Type YES: " ok
[ "$ok" = "YES" ] || exit 1

diskutil unmountDisk "$DISK"

echo "Step 1/5: erase the partition table."
dd if=/dev/zero of="$RDISK" bs=$BS count=1 2>/dev/null
sleep 2

echo "Step 2/5: write and compare blocks 1..end (no partition table, so no mount)."
dd if="$IMG" of="$RDISK" bs=$BS skip=1 seek=1
sync
# cmp arguments 3 and 4 are byte offsets in each file.
if ! cmp -n "$REST" "$IMG" "$RDISK" "$BS" "$BS"; then
  echo "MISMATCH in blocks 1..end. The card or the reader is bad. Do not boot this card."
  exit 1
fi
echo "  blocks 1..end: MATCH"

echo "Step 3/5: write and compare block 0 (partition table)."
dd if="$IMG" of="$RDISK" bs=$BS count=1 2>/dev/null
sync
if ! cmp -n "$BS" "$IMG" "$RDISK"; then
  echo "MISMATCH in block 0. Do not boot this card."
  exit 1
fi
echo "  block 0: MATCH"
echo "MATCH: the full image is on the card."

echo "Step 4/5: wait for macOS to finish with the card."
sleep 6
diskutil unmountDisk "$DISK" || true

echo "Step 5/5: check the FAT file system (read-only)."
if fsck_msdos -n "${RDISK}s1"; then
  echo "  FAT check: OK"
else
  echo "  FAT check reported problems. Do not boot this card."
fi

diskutil eject "$DISK" || echo "Eject failed. Remove the card manually."
