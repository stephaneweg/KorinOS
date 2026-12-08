# usbcheck.sh : usbd sous QEMU raspi4b (DWC2 : port USB-C du Pi 4), à comparer entre l'asm et le C
# (python3 -I tools/pi/kernel_compare.py --usb-full --script tools/pi/usbcheck.sh --svc-c usbd
#  [--c build/kernel8-asm.img]) : les périphériques publiés sur le bus, le réseau par usb-net (bulk et
# lecture sans attente), la clé (bulk : usbtest, copies), la carte son USB (isochrone). Lancé dans /bt.
cd /bt
mkdir /tmp/w
f() { while IFS= read -r l; do m="${l% (* Ko/s)}"; m="${m% (* KB/s)}"; n="${m% [0-9]* ms}"; if [ "$n" != "$m" ]; then echo "$n T ms"; else echo "$l"; fi; done; }
sleep 5
echo "=== bus"
bus list | grep korin.usb
echo "=== réseau (usb-net)"
ping 10.0.2.2 4 | f
echo "=== clé (usb-storage)"
ls /media/usb0
cat /media/usb0/README.TXT | head -3
usbtest | sed 's/[0-9][0-9]* ms$/T ms/'
/bin/echo "code $?"
cp big.txt /media/usb0/big.txt; diff big.txt /media/usb0/big.txt && echo "copie identique"
cp /media/usb0/gros.bin /tmp/w/g.bin; wc -c < /tmp/w/g.bin; hexdump -n 32 /tmp/w/g.bin
rm /media/usb0/big.txt
echo "=== son (usb-audio)"
soundctl | sed 's/génération [0-9]*/génération N/; s/crête [0-9]*/crête N/'
play /res/audiotest/w8m.wav | grep -v ' / '
soundctl | sed 's/génération [0-9]*/génération N/; s/crête [0-9]*/crête N/'
echo "=== fin"
