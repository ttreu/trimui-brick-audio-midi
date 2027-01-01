#!/bin/sh
# Starts Audio-Test. Writes only to its own folder.
cd "$(dirname "$0")" || exit 1
export LD_LIBRARY_PATH="/usr/trimui/lib:$LD_LIBRARY_PATH"
chmod +x ./audiotest 2>/dev/null
rm -f usb-role.txt
# Technical report about the USB ports, only on the first start and in the background
[ -s usb-info.txt ] || sh ./usb-info.sh &
./audiotest > log.txt 2>&1
echo "== app closed, uptime $(cut -d' ' -f1 /proc/uptime)" >> usb-role.txt
# Always put the bottom port back to charging, even if the app crashed
sh ./usb-role.sh device >> usb-role.txt 2>&1
echo "== done, uptime $(cut -d' ' -f1 /proc/uptime)" >> usb-role.txt
