#!/bin/sh
# Records how the USB ports are set up. Changes nothing, writes only to its own folder.
# Careful: NEVER read usb_host, usb_device or usb_null. On Allwinner, reading them already switches the port.
cd "$(dirname "$0")" || exit 1
show() { for f in "$@"; do [ -f "$f" ] && [ -r "$f" ] && echo "$f: $(head -c 300 "$f" 2>/dev/null | tr '\0\n' '  ')"; done; }
{
echo "== System"; uname -a; id; show /proc/cmdline /etc/version
echo "== Port role"; find /sys/devices -name 'otg_role' 2>/dev/null | while read -r f; do show "$f"; done
show /sys/class/udc/*/state
echo "== USB buses and devices"
for d in /sys/bus/usb/devices/*; do [ -d "$d" ] && echo "$d -> $(readlink "$d")" && show "$d/product" "$d/idVendor" "$d/idProduct" "$d/bMaxPower"; done
echo "== Power"; for d in /sys/class/power_supply/*; do [ -f "$d/uevent" ] && echo "$d" && cat "$d/uevent"; done
for d in /sys/class/regulator/*; do show "$d/name" "$d/state" "$d/microvolts"; done
echo "== Device tree"
for d in $(find /proc/device-tree/ -type d 2>/dev/null | grep -iE 'usb|hci|otg|udc|vbus'); do echo "$d: $(ls "$d" | tr '\n' ' ')"; show "$d/status" "$d/compatible"; done
echo "== Kernel"; zcat /proc/config.gz 2>/dev/null | grep -iE 'usb|snd|midi|modules|typec'
echo "== Drivers"; cat /proc/modules; cat /proc/asound/cards
echo "== Storage"; cat /proc/partitions; cat /proc/mounts
echo "== Kernel messages about USB"; dmesg 2>/dev/null | grep -iE 'usb|otg|hci|vbus|axp|typec' | tail -150
} > usb-info.txt 2>&1
# Device tree as a file, to read it on a computer
[ -r /sys/firmware/fdt ] && cat /sys/firmware/fdt > device-tree.dtb 2>/dev/null
exit 0
