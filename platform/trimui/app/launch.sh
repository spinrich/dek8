#!/bin/sh
# TrimUI app launcher for Dek8.
cd "$(dirname "$0")"
export LD_LIBRARY_PATH=".:/usr/trimui/lib:/usr/lib:$LD_LIBRARY_PATH"
export SDL_AUDIODRIVER=alsa
# keep the CPU clocked up while the synth runs (restored on exit)
GOV=/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
OLD_GOV="$(cat $GOV 2>/dev/null)"
echo performance > $GOV 2>/dev/null
./dek8 "$@" > dek8.log 2>&1
[ -n "$OLD_GOV" ] && echo "$OLD_GOV" > $GOV 2>/dev/null
# if Dek8 had the USB port in KEYBOARD (host) mode and didn't get to switch it back
# (crash / power key), return it to device mode so charging and ADB work again
if grep -q '^usbhost=1' dek8.ini 2>/dev/null; then
    echo 0 > /sys/devices/platform/soc/usbc0/axp_5v 2>/dev/null
    cat /sys/devices/platform/soc/usbc0/usb_device > /dev/null 2>&1
fi
