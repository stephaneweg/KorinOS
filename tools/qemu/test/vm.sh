# vm.sh : la ligne de commande du front end « Machines virtuelles » (docs/QEMU.md §7), sur un disque qcow2 neuf ;
# le réseau démarre hello.elf par le TFTP de slirp (iPXE de virtio-net). QMP : port 4444 sur toutes les adresses
# (le front end : 127.0.0.1), pour l'essai depuis la machine hôte. Argument : l'accélérateur essayé d'abord (défaut nvmm,
# puis tcg) ; deuxième : le nombre de cœurs (défaut 2) ; troisième : show de -display korin (on, ou off : la
# fenêtre au SIGUSR2, /home/qemu/usr2).
# Sortie d'erreur : /tmp/vm-err.txt
/apps/qemu/bin/qemu-img create -f qcow2 /tmp/vm.qcow2 1G
/apps/qemu/bin/qemu-system-x86_64 -name Machine-essai -machine q35 -accel ${1:-nvmm} -accel tcg -smp ${2:-2},cores=${2:-2},threads=1 -m 128 -drive file=/tmp/vm.qcow2,if=virtio,format=qcow2 -netdev user,id=n0,tftp=/home/qemu,bootfile=hello.elf -device virtio-net-pci,netdev=n0 -audiodev korin,id=snd0 -device intel-hda -device hda-duplex,audiodev=snd0 -display korin,show=${3:-on} -device qemu-xhci -device usb-tablet -serial file:/tmp/vm-serial.txt -qmp tcp:0.0.0.0:4444,server=on,wait=off -pidfile /tmp/vm.pid 2>/tmp/vm-err.txt
