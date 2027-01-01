#!/bin/sh
# Test the bottom port switch against a fake /sys
set -e
T=$(mktemp -d); Z=$T/devices/platform/soc/usbc0; P=$T/class/power_supply/axp2202-usb; X="$(dirname "$0")/../package/Audio-Test/usb-role.sh"
mkdir -p "$Z" "$P"; export SYSROOT=$T DELAY=0
expect() { w=$1; shift; r=0; sh "$X" "$@" > "$T/out" 2>&1 || r=$?; [ "$r" = "$w" ] || { echo "FAILED: $* returned $r instead of $w"; cat "$T/out"; exit 1; }; }
expect 4 host
echo usb_device > "$Z/otg_role"; printf 'POWER_SUPPLY_PRESENT=1\nPOWER_SUPPLY_ONLINE=1\n' > "$P/uevent"
expect 2 host; grep -q usb_device "$Z/otg_role"
printf 'POWER_SUPPLY_PRESENT=0\nPOWER_SUPPLY_ONLINE=0\n' > "$P/uevent"
expect 0 host; grep -q usb_host "$Z/otg_role"; expect 0 host
printf 'POWER_SUPPLY_PRESENT=1\n' > "$P/uevent"; expect 0 device; grep -q usb_device "$Z/otg_role" # switching back always works
expect 4 nonsense
rm -r "$T"; echo "ROLE OK"
