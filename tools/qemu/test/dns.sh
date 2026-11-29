# dns.sh : le DNS de l'invité par le relais de slirp (10.0.2.3 -> le serveur DNS de Korin, net_info). iPXE démarre
# par le réseau et exécute dns.ipxe (TFTP de slirp) : « Could not resolve hostname » si le relais n'a pas de serveur.
# Argument : l'accélérateur (défaut tcg). Sortie d'erreur : /tmp/dns-err.txt
/apps/qemu/bin/qemu-system-x86_64 -name Essai-DNS -machine q35 -accel ${1:-tcg} -m 128 -netdev user,id=n0,tftp=/home/qemu,bootfile=dns.ipxe -device virtio-net-pci,netdev=n0 -display korin -serial file:/tmp/dns-serial.txt 2>/tmp/dns-err.txt
