#!/bin/sh
# ocellus-install.sh — installs "Ocellus" support on a Compute Module 5 running Flipper OS (Ocellus image).
#
# Run as root ON THE CM5, from the linux/ folder of the package:
#     sudo sh scripts/ocellus-install.sh
#
# What the script does:
#   1. installs the required tools (python3, iw, rfkill, systemd-container);
#   2. copies the overlay into /usr/lib/ocellus/ and the tools into /usr/local/;
#   3. enables the overlay in /boot/firmware/config.txt (Raspberry Pi firmware: one setting
#      for all Flipper OS profiles, kept across kernel updates);
#   4. installs the ocellusd service (shutdown, state, actions), the udev rules and the
#      commands ocellus, ocellus-profile and ocellus-doctor;
#   5. copies all of this into the other Flipper OS profiles.
# The actions of /etc/ocellus/actions.d that already exist are kept.
# Images built with linux/image/build-ocellus.sh already contain all of this.
# Uninstall: sudo sh scripts/ocellus-install.sh --uninstall
set -eu

HERE=$(cd "$(dirname "$0")/.." && pwd)
LIB=/usr/lib/ocellus
die() { echo "ERROR: $*" >&2; exit 1; }
[ "$(id -u)" = 0 ] || die "run as root (sudo)"

TOOLS="ocellus-apply-overlay ocellus-profile ocellus-doctor"
SERVICES="ocellusd.service"
ENTRIES=/boot/loader/entries
TOP=/run/ocellus-btrfs-top
booted=$(sed -n 's/.*rootflags=subvol=\([^ ,]*\).*/\1/p' /proc/cmdline)

install_into() {
    root=$1
    install -d "$root$LIB" "$root/usr/local/sbin" "$root/usr/local/bin" "$root/etc/udev/rules.d" \
        "$root/etc/systemd/system" "$root/etc/profile.d" "$root/etc/ocellus/actions.d"
    install -m 0644 "$HERE/dts/ocellus.dtbo" "$root$LIB/ocellus.dtbo"
    install -m 0644 "$HERE/dts/ocellus-overlay.dts" "$root$LIB/"
    for t in $TOOLS; do install -m 0755 "$HERE/scripts/$t" "$root/usr/local/sbin/$t"; done
    install -m 0644 "$HERE/services/ocellus_mcu.py" "$root$LIB/"
    install -m 0755 "$HERE/services/ocellusd" "$root/usr/local/sbin/ocellusd"
    install -m 0755 "$HERE/services/ocellus" "$root/usr/local/bin/ocellus"
    install -m 0644 "$HERE/scripts/ocellus-console.sh" "$root/etc/profile.d/ocellus-console.sh"
    for a in "$HERE"/services/actions.d/*; do
        [ -e "$root/etc/ocellus/actions.d/${a##*/}" ] || install -m 0755 "$a" "$root/etc/ocellus/actions.d/"
    done
    install -m 0644 "$HERE/udev/90-ocellus-serial.rules" "$root/etc/udev/rules.d/90-ocellus-serial.rules"
    for s in $SERVICES; do install -m 0644 "$HERE/systemd/$s" "$root/etc/systemd/system/$s"; done
    if [ -n "$root" ]; then
        # shellcheck disable=SC2086
        systemctl --root="$root" enable $SERVICES >/dev/null 2>&1 || \
            echo "WARNING: services not enabled in $root (run ocellus-install.sh from that profile)"
    fi
}
remove_from() {
    root=$1
    for s in $SERVICES; do
        rm -f "$root/etc/systemd/system/$s" "$root/etc/systemd/system/multi-user.target.wants/$s"
    done
    rm -f "$root/etc/udev/rules.d/90-ocellus-serial.rules"
    for t in $TOOLS ocellusd; do rm -f "$root/usr/local/sbin/$t"; done
    rm -f "$root/usr/local/bin/ocellus" "$root/etc/profile.d/ocellus-console.sh"
    for a in "$HERE"/services/actions.d/*; do rm -f "$root/etc/ocellus/actions.d/${a##*/}"; done     # yours stay
    rm -rf "${root:?}$LIB"
}
for_other_profiles() {
    [ "$(findmnt -no FSTYPE /)" = btrfs ] || return 0
    dev=$(findmnt -no SOURCE / | sed 's/\[.*//')
    mkdir -p "$TOP"
    mountpoint -q "$TOP" || mount -t btrfs -o subvolid=5 "$dev" "$TOP" || { echo "WARNING: cannot mount btrfs, other profiles not processed"; return 0; }
    for p in $(cat "$ENTRIES"/*.conf 2>/dev/null | sed -n 's/^options.*rootflags=subvol=\([^ ,]*\).*/\1/p' | sort -u); do
        [ "$p" = "$booted" ] && continue
        [ -d "$TOP/$p/etc" ] || continue
        echo "   profile $p"
        "$1" "$TOP/$p"
    done
    umount "$TOP" 2>/dev/null || true
}

if [ "${1:-}" = "--uninstall" ]; then
    /usr/local/sbin/ocellus-apply-overlay --remove || true
    # shellcheck disable=SC2086
    systemctl disable --now $SERVICES 2>/dev/null || true
    remove_from ""
    echo "== Other profiles"
    for_other_profiles remove_from
    systemctl daemon-reload 2>/dev/null || true
    echo "Uninstalled. Reboot."
    exit 0
fi

grep -q "Compute Module 5" /proc/device-tree/model 2>/dev/null || \
    echo "WARNING: /proc/device-tree/model does not look like a Compute Module 5 ($(tr -d '\0' < /proc/device-tree/model 2>/dev/null))"

echo "== Packages"
apt-get update -qq || true
apt-get install -y python3 iw rfkill systemd-container || \
    echo "WARNING: packages not installed (no Internet?). Flipper OS already has python3, iw and rfkill."

echo "== Files, udev rules (/dev/ocellus-nfc, /dev/ocellus-console), services"
install_into ""
udevadm control --reload-rules 2>/dev/null || true
systemctl daemon-reload
# shellcheck disable=SC2086
systemctl enable $SERVICES
systemctl restart ocellusd.service 2>/dev/null || true

echo "== Same files in the other Flipper OS profiles"
for_other_profiles install_into

echo "== Enabling the overlay (config.txt, all profiles at once)"
/usr/local/sbin/ocellus-apply-overlay
/usr/local/sbin/ocellus-apply-overlay --status

echo
echo "Done. Reboot the CM5 (sudo reboot)."
echo "After reboot: the screen should show FlipCTL. If in doubt: sudo ocellus-doctor (step-by-step diagnostic)."
