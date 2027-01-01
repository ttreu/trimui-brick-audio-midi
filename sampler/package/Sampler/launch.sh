#!/bin/sh
# Starts Sampler. Writes only to its own folder.
cd "$(dirname "$0")" || exit 1
export LD_LIBRARY_PATH="/usr/trimui/lib:$LD_LIBRARY_PATH"
chmod +x ./sampler 2>/dev/null
rm -f usb-role.txt
[ -f log.txt ] && mv -f log.txt log-before.txt
./sampler > log.txt 2>&1
# Always put the bottom port back to charging, even if the app crashed
sh ./usb-role.sh device >> usb-role.txt 2>&1
