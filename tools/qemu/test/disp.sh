# disp.sh : essai de -display korin, -audiodev korin, -netdev user (e1000, TFTP de slirp : iPXE charge hello.elf)
# et du QMP (port 4444 sur toutes les adresses : tools/qemu/pctest.py run --hostfwd tcp:127.0.0.1:4444-:4444).
# Arguments : l'accélérateur (défaut : tcg). Sortie d'erreur : /tmp/disp-err.txt
/apps/qemu/bin/qemu-system-x86_64 -name Essai-Korin -machine q35 -accel ${1:-tcg} -m 64 -display korin -audiodev korin,id=snd0 -device intel-hda -device hda-duplex,audiodev=snd0 -boot n -netdev user,id=n0,tftp=/home/qemu,bootfile=hello.elf -device e1000,netdev=n0 -qmp tcp:0.0.0.0:4444,server=on,wait=off 2>/tmp/disp-err.txt
