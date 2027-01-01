#!/bin/sh
# Switch the bottom USB-C port: "host" = plug in a keyboard, "device" = charging/computer (default).
# Lasts only while the Brick is running. After a reboot the factory setting is back.
# Exit code: 0 switched, 2 power is coming in on the bottom port, 3 could not switch, 4 port not found
S="${SYSROOT:-/sys}"; Z="$S/devices/platform/soc/usbc0"; P="$S/class/power_supply/axp2202-usb/uevent"; W="${DELAY:-2}"
role() { cat "$Z/otg_role" 2>/dev/null; }
powered() { grep -qE '^POWER_SUPPLY_(PRESENT|ONLINE)=1' "$P"; }
settle() { n=0; while [ $n -lt "$W" ]; do case "$(role)" in *"$want"*) return;; esac; sleep 1; n=$((n + 1)); done; } # wait only as long as needed
state() {
    echo "  role: $(role)"; grep -E 'PRESENT|ONLINE|VOLTAGE_NOW' "$P" | tr '\n' ' '; echo
    for d in "$S"/class/regulator/*; do case "$(cat "$d/name" 2>/dev/null)" in *vbus*|*vmid*) echo "  $(cat "$d/name"): $(cat "$d/state" 2>/dev/null)";; esac; done
    for d in "$S"/bus/usb/devices/*; do [ -f "$d/product" ] && echo "  $(basename "$d"): $(cat "$d/product")"; done
}
echo "== $1, uptime $(cut -d' ' -f1 /proc/uptime 2>/dev/null)"
case "$1" in host|device) ;; *) exit 4;; esac
[ -f "$Z/otg_role" ] && [ -f "$P" ] || { echo "  not found"; exit 4; }
want="usb_$1"; state
case "$(role)" in *"$want"*) exit 0;; esac
# In host mode the port puts out 5 V itself, so never switch while a charger or computer is connected
if [ "$1" = host ] && powered; then echo "  power is coming in on the bottom port, not switched"; exit 2; fi
echo "$want" > "$Z/otg_role"; settle
# Older Allwinner kernels switch as soon as the file of the same name is read
case "$(role)" in *"$want"*) ;; *) echo "  second method"; cat "$Z/$want"; settle;; esac
state; dmesg 2>/dev/null | tail -25
case "$(role)" in *"$want"*) exit 0;; esac
# Do not leave the port half switched
[ "$1" = host ] && echo usb_device > "$Z/otg_role"
exit 3
