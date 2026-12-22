#!/bin/bash
# Ocellus - builds the complete Flipper OS image for the Compute Module 5.
#
# This script reuses the official Flipper OS build scripts
# (flipperone-linux-build-scripts) and replaces only what depends on the board:
#   1. the kernel: Raspberry Pi branch rpi-7.4.y + Flipper One drivers (patch);
#   2. U-Boot: Flipper fork (BLS bootmeth) built for rpi_arm64;
#   3. a few files of the image (ttyAMA0 console, firmware DT, FAT partition,
#      ocellus tools, Pi Wi-Fi/BT firmware);
#   4. the final assembly (FAT partition no. 1 instead of the raw Rockchip loader).
#
# Run it on a Debian 13 (trixie) arm64 or amd64 machine with debos, mmdebstrap,
# bmaptool, zeekstd, mtools, dosfstools, gcc-aarch64-linux-gnu, rust (for FlipCTL),
# preferably with /dev/kvm. Allow 1 to 3 hours and ~40 GB of free space.
#
# Usage: bash build-ocellus.sh [step...]
#   steps: sources kernel uboot adapt rootfs images   (default: all, in order)
#
# Useful variables: WORK (work folder, default ./work), IMGSIZE (6GiB), JOBS.

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
PKG="$(cd "$HERE/.." && pwd)"                 # linux/ folder of the Ocellus package
: "${WORK:=$PWD/work}"
: "${JOBS:=$(nproc)}"
: "${IMGSIZE:=6GiB}"
: "${CROSS_COMPILE:=aarch64-linux-gnu-}"
export IMGSIZE

# Pinned versions (the ones the package was written and checked with)
FLIPPER_BUILD_GIT=https://github.com/flipperdevices/flipperone-linux-build-scripts.git
FLIPPER_BUILD_REV=c35c0e0
BTRFS_TOOLS_GIT=https://github.com/flipperdevices/flipperos-btrfs-tools.git
BTRFS_TOOLS_REV=b3f8f5c
RPI_LINUX_GIT=https://github.com/raspberrypi/linux.git
RPI_LINUX_BRANCH=rpi-7.4.y
RPI_LINUX_REV=5bb9920988815b5d166d833422b944e94a57ffe0
UBOOT_GIT=https://github.com/flipperdevices/u-boot.git
UBOOT_BRANCH=rk3576
UBOOT_REV=d799c067ba1b1a979839ad0449f6408250258f69

FB="$WORK/flipper-build"      # working copy of the Flipper scripts
LNX="$WORK/linux"
UB="$WORK/u-boot"

log() { printf '\n=== %s ===\n' "$*"; }

clone_at() { # $1 url  $2 dir  $3 rev  [$4 branch]
	if [ ! -d "$2/.git" ]; then
		if [ -n "${4:-}" ]; then
			git clone --filter=blob:none -b "$4" "$1" "$2"
		else
			git clone --filter=blob:none "$1" "$2"
		fi
	fi
	git -C "$2" fetch -q origin "$3" 2>/dev/null || git -C "$2" fetch -q origin
	git -C "$2" checkout -q -f "$3"
}

step_sources() {
	log "Sources"
	mkdir -p "$WORK"
	clone_at "$FLIPPER_BUILD_GIT" "$FB" "$FLIPPER_BUILD_REV"
	clone_at "$BTRFS_TOOLS_GIT" "$FB/src/btrfs-tools" "$BTRFS_TOOLS_REV" dev
	clone_at "$RPI_LINUX_GIT" "$LNX" "$RPI_LINUX_REV" "$RPI_LINUX_BRANCH"
	clone_at "$UBOOT_GIT" "$UB" "$UBOOT_REV" "$UBOOT_BRANCH"
}

step_kernel() {
	log "Raspberry Pi kernel $RPI_LINUX_BRANCH + Flipper One drivers"
	cd "$LNX"
	git reset -q --hard "$RPI_LINUX_REV"
	git -c user.name=ocellus -c user.email=ocellus@localhost am -q "$PKG"/kernel/0001-*.patch
	make ARCH=arm64 CROSS_COMPILE="$CROSS_COMPILE" bcm2712_defconfig
	./scripts/kconfig/merge_config.sh -m .config \
		"$PKG"/kernel/flipperos-common.config "$PKG"/kernel/ocellus.config
	make ARCH=arm64 CROSS_COMPILE="$CROSS_COMPILE" olddefconfig
	# The fragment must have survived the merge: otherwise the image would boot with no display or buttons
	for s in MFD_FLIPPER_ONE TINYDRM_FLIPPER_ONE_DISPLAY INPUT_FLIPPER_ONE BTRFS_FS PWM_RP1 MFD_RP1 COMMON_CLK_RP1_SDIO; do
		grep -q "^CONFIG_${s}=y" .config || { echo "CONFIG_$s missing from .config" >&2; exit 1; }
	done
	rm -f ../linux-*.deb ../linux-upstream_* ../linux-*.buildinfo ../linux-*.changes
	make ARCH=arm64 CROSS_COMPILE="$CROSS_COMPILE" -j"$JOBS" bindeb-pkg
	rm -rf "$FB/prebuilt/linux" && mkdir -p "$FB/prebuilt/linux"
	mv ../linux-image-*.deb ../linux-headers-*.deb ../linux-libc-dev_*.deb "$FB/prebuilt/linux/"
	# DTBs and overlays for the FAT partition of the first image
	rm -rf "$WORK/dtbs" && make ARCH=arm64 CROSS_COMPILE="$CROSS_COMPILE" \
		INSTALL_DTBS_PATH="$WORK/dtbs" dtbs_install
}

step_uboot() {
	log "Flipper U-Boot (BLS bootmeth) for the Compute Module 5"
	cd "$UB"
	git reset -q --hard "$UBOOT_REV"
	git apply "$PKG"/u-boot/0001-rpi-env-boot-mmc.patch
	make CROSS_COMPILE="$CROSS_COMPILE" rpi_arm64_defconfig
	./scripts/kconfig/merge_config.sh -m .config "$PKG"/u-boot/ocellus.config
	make CROSS_COMPILE="$CROSS_COMPILE" olddefconfig
	make CROSS_COMPILE="$CROSS_COMPILE" -j"$JOBS"
	mkdir -p "$WORK/out"
	cp u-boot.bin "$WORK/out/u-boot.bin"
}

step_adapt() {
	log "Adapting the Flipper scripts to the Compute Module 5"
	bash "$HERE"/adapt-flipper.sh "$FB" "$PKG" "$WORK"
}

step_rootfs() {
	log "Ospack, FlipCTL and btrfs file system (Flipper scripts)"
	cd "$FB"
	# KEEP_SRC=keep: keep the btrfs-tools already adapted to the Pi instead of cloning them again
	KEEP_SRC=keep IMGSIZE="$IMGSIZE" ./build-rootfs-img.sh
}

step_images() {
	log "Final image (CM5 eMMC)"
	bash "$HERE"/assemble-image.sh "$FB/out" "$WORK" "$PKG"
}

STEPS=("$@")
[ ${#STEPS[@]} -gt 0 ] || STEPS=(sources kernel uboot adapt rootfs images)
for s in "${STEPS[@]}"; do
	case "$s" in
	sources|kernel|uboot|adapt|rootfs|images) "step_$s" ;;
	*) echo "unknown step: $s" >&2; exit 2 ;;
	esac
done
log "Done. Image: $FB/out/ocellus-flipperos-*.img.zst"
