#!/bin/bash
# Construit aube-pi4.img (Debian arm64 + bureau Aube). À lancer en root sur Debian/Ubuntu (x86_64 ou arm64).
set -euo pipefail
cd "$(dirname "$0")"
. config/aube.conf
[ "$(id -u)" = 0 ] || { echo "Lancez en root (sudo ./build.sh)"; exit 1; }
for t in debootstrap parted mkfs.vfat mkfs.ext4 losetup rsync xz; do
  command -v "$t" >/dev/null || { echo "Manque : $t (apt install debootstrap qemu-user-static binfmt-support parted dosfstools e2fsprogs rsync xz-utils)"; exit 1; }
done
if [ "$(uname -m)" != aarch64 ] && [ ! -e /usr/bin/qemu-aarch64-static ]; then
  echo "Manque qemu-user-static"; exit 1
fi

OUT=build; IMG=$OUT/aube-pi4.img; ROOT=$OUT/mnt
mkdir -p "$OUT" "$ROOT"
LOOP=""
cleanup() {
  set +e
  for m in dev/pts dev proc sys boot/firmware ""; do umount -lR "$ROOT/$m" 2>/dev/null; done
  [ -n "$LOOP" ] && losetup -d "$LOOP"
}
trap cleanup EXIT

echo "== Image disque"
rm -f "$IMG"; truncate -s "$IMG_SIZE" "$IMG"
parted -s "$IMG" mklabel msdos \
  mkpart primary fat32 4MiB "$((BOOT_SIZE_MB+4))MiB" \
  mkpart primary ext4 "$((BOOT_SIZE_MB+4))MiB" 100%
LOOP=$(losetup --show -fP "$IMG")
mkfs.vfat -F32 -n BOOT "${LOOP}p1"
mkfs.ext4 -L rootfs -F "${LOOP}p2"
mount "${LOOP}p2" "$ROOT"
mkdir -p "$ROOT/boot/firmware"
mount "${LOOP}p1" "$ROOT/boot/firmware"

echo "== debootstrap ($SUITE)"
debootstrap --arch arm64 --variant=minbase --components=main,contrib,non-free,non-free-firmware \
  --include=apt,ca-certificates,gnupg "$SUITE" "$ROOT" "$MIRROR"

echo "== Superposition (overlay)"
rsync -a overlay/ "$ROOT/"
cp config/packages.list "$ROOT/tmp/packages.list"
cp scripts/chroot-setup.sh "$ROOT/tmp/chroot-setup.sh"
cp config/aube.conf "$ROOT/tmp/aube.conf"
cat > "$ROOT/etc/apt/sources.list" <<EOS
deb $MIRROR $SUITE main contrib non-free non-free-firmware
deb $MIRROR $SUITE-updates main contrib non-free non-free-firmware
deb http://security.debian.org/debian-security $SUITE-security main contrib non-free non-free-firmware
EOS
cat > "$ROOT/etc/fstab" <<EOS
LABEL=rootfs  /              ext4  defaults,noatime  0 1
LABEL=BOOT    /boot/firmware vfat  defaults,umask=0077  0 2
tmpfs         /tmp           tmpfs defaults,nosuid  0 0
EOS

mount -t proc proc "$ROOT/proc"; mount -t sysfs sys "$ROOT/sys"
mount --bind /dev "$ROOT/dev"; mount --bind /dev/pts "$ROOT/dev/pts"
cp /etc/resolv.conf "$ROOT/etc/resolv.conf"

echo "== Configuration dans le chroot"
chroot "$ROOT" /bin/bash /tmp/chroot-setup.sh

rm -f "$ROOT"/tmp/{packages.list,chroot-setup.sh,aube.conf}
: > "$ROOT/etc/resolv.conf"
sync
cleanup; trap - EXIT; LOOP=""
echo "== Compression"
xz -T0 -k -f "$IMG"
echo "Terminé : $IMG.xz  (écrire avec : xzcat $IMG.xz | sudo dd of=/dev/sdX bs=4M status=progress)"
