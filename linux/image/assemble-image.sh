#!/bin/bash
# Ocellus - assembles the eMMC image from the btrfs produced by the Flipper scripts.
# Called by build-ocellus.sh:  assemble-image.sh <flipper-build/out> <work> <linux/ package>
#
# Same GPT layout as Flipper OS, except for the first partition:
#   1  firmware  1 MiB - 60 MiB  FAT32 (EFI System type): config.txt, u-boot.bin, DTBs, overlays
#                                 -> read by the CM5 EEPROM (the RK3576 had its raw loader here)
#   2  metadata 60 MiB - 64 MiB  unchanged (Flipper OS metadata)
#   3  root     64 MiB - end      Flipper OS btrfs (profiles @Basic, @Desktop-Computer, ...)
set -euo pipefail

OUT="$1"; WORK="$2"; PKG="$3"
: "${IMGSIZE:=6GiB}"
: "${ZSTD_LEVEL:=9}"
: "${BUILD_ID:=$(date -u '+%Y%m%d-%H%M')}"

ROOTFS="$OUT/debian-rootfs.img.zst"
[ -f "$ROOTFS" ] || { echo "missing $ROOTFS (rootfs step)" >&2; exit 1; }
[ -f "$WORK/out/u-boot.bin" ] || { echo "missing $WORK/out/u-boot.bin (uboot step)" >&2; exit 1; }
[ -d "$WORK/dtbs" ] || { echo "missing $WORK/dtbs (kernel step)" >&2; exit 1; }

IMG="$OUT/ocellus-flipperos-$BUILD_ID.img"
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT

echo "Partition table"
rm -f "$IMG"; truncate -s "$IMGSIZE" "$IMG"
sfdisk -q "$IMG" <<EOF
label: gpt
first-lba: 2048
start=1MiB,  size=59MiB, name=firmware, type=C12A7328-F81F-11D2-BA4B-00A0C93EC93B
start=60MiB, size=4MiB,  name=metadata, type=8DA63339-0007-60C0-C436-083AC8230908
start=64MiB, size=+,     name=root,     type=B921B045-1DF0-41C3-AF44-4C6F280D3FAE, attrs="LegacyBIOSBootable"
EOF

echo "Flipper OS btrfs file system"
read -r START COUNT < <(sfdisk -d "$IMG" | awk -F'[, =:]+' '/name="root"/ { print $3, $5 }')
bmaptool copy "$ROOTFS" "$TMP/rootfs.img"
if bmaptool --help 2>&1 | grep -q subrange; then
	bmaptool subrange --dest-seek $((START * 512)) --length $((COUNT * 512)) "$TMP/rootfs.img" "$IMG"
else	# bmaptool too old (< 3.9): dd, keeping the holes
	dd if="$TMP/rootfs.img" of="$IMG" bs=1M seek=$((START * 512 / 1048576)) conv=notrunc,sparse status=none
fi
rm -f "$TMP/rootfs.img"

echo "Firmware partition (FAT32)"
FAT_OFF=$((1024 * 1024))
mkfs.vfat -F 32 -s 1 -n OCELLUSBOOT --offset=$((FAT_OFF / 512)) "$IMG" $((59 * 1024)) >/dev/null
M="$IMG@@$FAT_OFF"
mcopy -i "$M" "$PKG/boot/config.txt" ::config.txt
mcopy -i "$M" "$WORK/out/u-boot.bin" ::u-boot.bin
find "$WORK/dtbs" -name 'bcm2712*-rpi-cm5*.dtb' -exec mcopy -i "$M" {} :: \;
mmd -i "$M" ::overlays
find "$WORK/dtbs" -path '*overlays*' \( -name '*.dtbo' -o -name 'overlay_map.dtb' \) \
	-exec mcopy -o -i "$M" {} ::overlays/ \;
mcopy -o -i "$M" "$PKG/dts/ocellus.dtbo" ::overlays/ocellus.dtbo
for f in config.txt u-boot.bin bcm2712-rpi-cm5-cm5io.dtb overlays/ocellus.dtbo overlays/vc4-kms-v3d-pi5.dtbo; do
	mdir -i "$M" "::$f" >/dev/null 2>&1 || { echo "missing from the FAT partition: $f" >&2; exit 1; }
done

echo "Compressing"
bmaptool create -o "$IMG.bmap" "$IMG"
zstd -f -T0 -"$ZSTD_LEVEL" -o "$IMG.zst" "$IMG"
rm -f "$IMG"
echo "Image ready: $IMG.zst (+ .bmap)"
echo "To write it: Flash button on the Pico; on the PC, rpiboot -d mass-storage-gadget64, then"
echo "           sudo bmaptool copy $IMG.zst /dev/sdX   (or Raspberry Pi Imager > custom image)"
