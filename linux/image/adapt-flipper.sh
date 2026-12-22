#!/bin/bash
# Ocellus - adapts a copy of the Flipper OS build scripts to the Compute Module 5.
# Called by build-ocellus.sh:  adapt-flipper.sh <flipper-build> <linux/ package> <work>
#
# What changes (everything else in Flipper OS is kept as is: btrfs profiles,
# FlipCTL, NetworkManager, cog, KDE, Kodi, router...):
#   - flipper-bls.sh: serial console ttyAMA0 (Pi UART0, to the Pico) instead of the
#     Rockchip ttyS0/ttyS4; "broadcom" DTB folder;
#   - /etc/kernel/devicetreedir = no: U-Boot passes on the Pi firmware's DT
#     (ocellus overlay already applied by config.txt);
#   - mount of the FAT partition /boot/firmware and a kernel hook that copies DTBs/overlays to it;
#   - ocellus tools, udev rules, services, Ocellus overlay;
#   - Wi-Fi/BT firmware of the CM5's CYW43455 (RPi-Distro repositories);
#   - RK3576-only services disabled (GPIO EXT, USB gadget).
set -euo pipefail

FB="$1"; PKG="$2"; WORK="$3"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$FB/overlays/ocellus-root"     # tree copied as is to the root of the image

cd "$FB"
git checkout -q -- . 2>/dev/null || true     # start again from a clean copy when run again

# --- 1. flipper-bls.sh (in the copy of btrfs-tools that build-ospack.sh will use) ---
BLS=src/btrfs-tools/libs/flipper-bls.sh
[ -f "$BLS" ] || { echo "not found: $BLS" >&2; exit 1; }
git -C src/btrfs-tools checkout -q -- libs/flipper-bls.sh
sed -i \
	-e 's/^VENDOR=rockchip$/VENDOR=broadcom/' \
	-e 's/console=ttyS0,1500000n8/console=ttyAMA0,1500000n8/g' \
	-e '/console=ttyS4,1500000n8/d' \
	-e '/fbcon=map:1/d' \
	"$BLS"
grep -q 'VENDOR=broadcom' "$BLS" && grep -q 'ttyAMA0' "$BLS" && ! grep -q 'ttyS4' "$BLS" \
	|| { echo "incomplete patch of $BLS (did the file change?)" >&2; exit 1; }
# Once the ttyS4/fbcon lines are removed, the non-FIQ branch must still be written:
bash -n "$BLS"

# --- 2. Flipper system configuration: what does not apply to the CM5 ---
rm -f overlays/configs/systemd/system/multi-user.target.wants/ext-gpio.service \
      overlays/configs/systemd/system/multi-user.target.wants/usb-ncm-mtp-acm-gadget.service
# The banner/hostname reads the DT: on the Pi the compatible is raspberrypi,5-compute-module
sed -i 's/\$2 != "rk3576"/$2 != "rk3576" \&\& $2 != "bcm2712"/' overlays/usr/local/bin/set-hostname-and-banner.sh
# Machine name: ocellus-xxxxxx (start of the serial number)
H=overlays/usr/local/bin/set-hostname-and-banner.sh
sed -i -e 's/^device=\$(echo .*/device=ocellus/' -e 's/ Welcome to FlipperOne =/ Welcome to Ocellus ====/' "$H"
grep -q '^device=ocellus$' "$H" && grep -q 'Welcome to Ocellus' "$H" || { echo "incomplete patch of $H" >&2; exit 1; }

# --- 3. Ocellus tree added to the image ---
rm -rf "$ROOT"; mkdir -p "$ROOT"
cp -a "$HERE"/overlay/. "$ROOT"/
# The package may have been copied through a file system without exec bits or symlinks
chmod 0755 "$ROOT/etc/kernel/postinst.d/zz-ocellus-firmware"
mkdir -p "$ROOT/etc/systemd/system/local-fs.target.wants"
ln -sfn ../boot-firmware.mount "$ROOT/etc/systemd/system/local-fs.target.wants/boot-firmware.mount"
install -d "$ROOT/usr/lib/ocellus" "$ROOT/usr/local/sbin" "$ROOT/etc/udev/rules.d" \
	"$ROOT/etc/systemd/system/multi-user.target.wants" "$ROOT/usr/lib/firmware/brcm" \
	"$ROOT/usr/lib/firmware/cypress" "$ROOT/usr/share/ocellus/firmware-boot"
install -m 0644 "$PKG/dts/ocellus.dtbo" "$PKG/dts/ocellus-overlay.dts" "$ROOT/usr/lib/ocellus/"
for t in ocellus-apply-overlay ocellus-profile ocellus-doctor; do
	install -m 0755 "$PKG/scripts/$t" "$ROOT/usr/local/sbin/$t"
done
install -m 0644 "$PKG/udev/90-ocellus-serial.rules" "$ROOT/etc/udev/rules.d/"
install -m 0644 "$PKG/systemd/ocellusd.service" "$ROOT/etc/systemd/system/"
ln -sf ../ocellusd.service "$ROOT/etc/systemd/system/multi-user.target.wants/ocellusd.service"
install -d "$ROOT/usr/local/bin" "$ROOT/etc/profile.d" "$ROOT/etc/ocellus/actions.d"
install -m 0644 "$PKG/services/ocellus_mcu.py" "$ROOT/usr/lib/ocellus/"
install -m 0755 "$PKG/services/ocellusd" "$ROOT/usr/local/sbin/ocellusd"
install -m 0755 "$PKG/services/ocellus" "$ROOT/usr/local/bin/ocellus"
install -m 0755 "$PKG"/services/actions.d/* "$ROOT/etc/ocellus/actions.d/"
install -m 0644 "$PKG/scripts/ocellus-console.sh" "$ROOT/etc/profile.d/"
# Serial console on ttyAMA0 (UART0, to the Pico): getty as on the Flipper One
ln -sf /lib/systemd/system/serial-getty@.service \
	"$ROOT/etc/systemd/system/multi-user.target.wants/serial-getty@ttyAMA0.service"
# Reference copy of the FAT partition content (to repair a board)
install -m 0644 "$PKG/boot/config.txt" "$ROOT/usr/share/ocellus/firmware-boot/config.txt"

# --- 4. CM5 Wi-Fi / Bluetooth firmware (CYW43455) ---
fetch() { # $1 url $2 branch $3 dir
	[ -d "$3/.git" ] || git clone -q --depth 1 --filter=blob:none -b "$2" "$1" "$3"
}
fetch https://github.com/RPi-Distro/firmware-nonfree.git trixie "$WORK/firmware-nonfree"
fetch https://github.com/RPi-Distro/bluez-firmware.git pios/trixie "$WORK/bluez-firmware"
NF="$WORK/firmware-nonfree/debian/added-firmware"
cp -a "$NF"/brcm/brcmfmac43455-sdio.raspberrypi,5-compute-module.* "$NF"/brcm/brcmfmac43455-sdio.txt "$ROOT/usr/lib/firmware/brcm/"
cp -a "$NF"/cypress/cyfmac43455-sdio-standard.bin "$NF"/cypress/cyfmac43455-sdio-minimal.bin \
      "$NF"/cypress/cyfmac43455-sdio.clm_blob "$ROOT/usr/lib/firmware/cypress/"
cp -a "$WORK/bluez-firmware/debian/firmware/broadcom/BCM4345C0.hcd" "$ROOT/usr/lib/firmware/brcm/"
# Raspberry Pi OS picks the "standard" or "minimal" firmware through update-alternatives;
# here "standard" is fixed (the most complete one, and the Raspberry Pi OS default).
ln -sf cyfmac43455-sdio-standard.bin "$ROOT/usr/lib/firmware/cypress/cyfmac43455-sdio.bin"
# The "raspberrypi,5-compute-module" .bin/.clm_blob files are links to ../cypress: check them
for f in "$ROOT"/usr/lib/firmware/brcm/brcmfmac43455-sdio.raspberrypi,5-compute-module.*; do
	[ -e "$f" ] || { echo "broken firmware link: $f" >&2; exit 1; }
done

# --- 5. Add the tree to the ospack (just before the NetworkManager permission fix) ---
YAML=debian-rk3576-ospack.yaml
python3 - "$YAML" <<'PY'
import sys, re
p = sys.argv[1]; s = open(p).read()
marker = "  - action: run\n    description: Fix permissions on NetworkManager connection profiles"
assert marker in s, "marker not found in " + p
add = ("  - action: overlay\n"
       "    description: Ocellus (ocellus tools, overlay, Pi Wi-Fi/BT firmware, /boot/firmware)\n"
       "    source: overlays/ocellus-root\n"
       "    destination: /\n\n")
if "overlays/ocellus-root" not in s:
    s = s.replace(marker, add + marker, 1)
open(p, "w").write(s)
PY

echo "Flipper scripts adapted to the Compute Module 5 in $FB"
