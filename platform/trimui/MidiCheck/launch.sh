#!/bin/sh
# MidiCheck (v2): read-only report on the Brick's USB, for getting MIDI in.
#  Part 1: can the Brick be a USB *host* for a USB-MIDI cable / keyboard (the Osmose)?
#  Part 2: can it be a USB MIDI *device* for a computer? (first version's checks)
# Changes nothing. Run it with the MIDI cable plugged into the Brick. Writes midicheck2.txt.
cd "$(dirname "$0")"
OUT="$(pwd)/midicheck2.txt"
{
echo "=== MidiCheck v2 $(date) ==="
uname -a

echo; echo "##### PART 1: USB HOST (cable/keyboard plugged INTO the Brick)"
echo "--- kernel config (host controllers, USB audio/MIDI class driver)"
if [ -r /proc/config.gz ]; then
    zcat /proc/config.gz | grep -E "^CONFIG_USB=|USB_SUPPORT|USB_EHCI|USB_OHCI|USB_XHCI|USB_MUSB|SUNXI|SND_USB|USB_AUDIO|USB_ANNOUNCE|USB_OTG|USB_HID="
else
    echo "no /proc/config.gz"
fi
echo "--- usbc0 (Allwinner OTG port control)"
D=/sys/devices/platform/soc/usbc0
if [ -d $D ]; then
    ls -la $D
    # NOT usb_host / usb_device / usb_null: reading those switches the port's role
    for f in axp_5v otg_role hw_scan_debug; do
        [ -r "$D/$f" ] && echo "$f = $(head -c 200 $D/$f 2>/dev/null | tr '\n' ' ')"
    done
fi
echo "--- USB devices the Brick currently sees"
for d in /sys/bus/usb/devices/*; do
    [ -f "$d/idVendor" ] || continue
    echo "$(basename $d): $(cat $d/idVendor):$(cat $d/idProduct) class=$(cat $d/bDeviceClass 2>/dev/null) \"$(cat $d/manufacturer 2>/dev/null) $(cat $d/product 2>/dev/null)\""
done
echo "--- USB interfaces (class 01 subclass 03 = MIDI)"
for i in /sys/bus/usb/devices/*:*; do
    [ -f "$i/bInterfaceClass" ] || continue
    drv=$(basename "$(readlink $i/driver 2>/dev/null)" 2>/dev/null)
    echo "$(basename $i): class=$(cat $i/bInterfaceClass) sub=$(cat $i/bInterfaceSubClass) driver=$drv"
done
echo "--- USB host controllers / drivers"
ls /sys/bus/usb/drivers 2>/dev/null
ls -la /sys/class/usb_host 2>/dev/null
for h in /sys/devices/platform/soc/*hci*; do [ -e "$h" ] && echo "$h"; done
echo "--- sound devices"
ls -la /dev/snd 2>/dev/null
cat /proc/asound/cards 2>/dev/null
echo "--- how the firmware switches USB roles"
grep -rnsE "usbc0|otg_role|usb_host|usb_device|hostmode|host_mode" /etc /usr/trimui/bin /usr/trimui/scripts 2>/dev/null | grep -v "^Binary" | head -n 40
grep -rlsE "usbc0|otg_role|usb_host" /etc /usr/trimui 2>/dev/null | head -n 20
echo "--- kernel log (USB lines)"
dmesg 2>/dev/null | grep -iE "usb|otg|hci|midi|snd" | tail -n 80

echo; echo "##### PART 2: USB DEVICE (Brick plugged into a computer)"
if [ -r /proc/config.gz ]; then
    zcat /proc/config.gz | grep -E "F_MIDI|SND_RAWMIDI|USB_CONFIGFS=|USB_CONFIGFS_F_FS"
fi
echo "--- configfs gadget functions"
ls /sys/kernel/config/usb_gadget/*/functions 2>/dev/null
echo "--- UDC"
ls /sys/class/udc 2>/dev/null
echo "=== done ==="
} > "$OUT" 2>&1
sync
