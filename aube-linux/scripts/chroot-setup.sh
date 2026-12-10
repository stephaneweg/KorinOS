#!/bin/bash
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive LC_ALL=C
. /tmp/aube.conf

echo "$HOSTNAME_" > /etc/hostname
echo "127.0.1.1 $HOSTNAME_" >> /etc/hosts
ln -sf "/usr/share/zoneinfo/$TIMEZONE_" /etc/localtime; echo "$TIMEZONE_" > /etc/timezone

apt-get update
# Ne pas installer les « recommends » en masse : image plus légère
echo 'APT::Install-Recommends "false";' > /etc/apt/apt.conf.d/90norecommends

# raspi-firmware lit ces valeurs lors de l'installation du noyau
cat > /etc/default/raspi-firmware <<EOD
ROOTPART=LABEL=rootfs
CMDLINE="console=tty1 rootwait fsck.repair=yes quiet splash"
EOD

grep -vE '^\s*(#|$)' /tmp/packages.list | xargs apt-get install -y

# Locales et clavier
sed -i "s/^# *\(${LOCALE_} \)/\1/; s/^# *\(en_US.UTF-8 \)/\1/" /etc/locale.gen
locale-gen; update-locale LANG="$LOCALE_"
cat > /etc/default/keyboard <<EOD
XKBMODEL="pc105"
XKBLAYOUT="$KBLAYOUT_"
EOD

# Compte utilisateur (mot de passe à changer à la première ouverture de session)
useradd -m -s /bin/bash -G sudo,audio,video,plugdev,netdev,render,input "$USERNAME_" || true
echo "$USERNAME_:$USERPASS_" | chpasswd
chage -d 0 "$USERNAME_"
sed -i "s/@USER@/$USERNAME_/" /etc/lightdm/lightdm-gtk-greeter.conf.d/10-aube.conf 2>/dev/null || true

# GPU : s'assurer que le pilote KMS est activé dans config.txt
CFG=/boot/firmware/config.txt
touch "$CFG"
grep -q '^dtoverlay=vc4-kms-v3d' "$CFG" || printf '\n[all]\ndtoverlay=vc4-kms-v3d\nmax_framebuffers=2\narm_64bit=1\ndisable_overscan=1\n' >> "$CFG"
update-initramfs -u -k all || true

# Chromium : réglages par défaut (accélération, sandbox, Wayland/X11)
mkdir -p /etc/chromium.d
echo 'export CHROMIUM_FLAGS="$CHROMIUM_FLAGS --ignore-gpu-blocklist --enable-gpu-rasterization --enable-features=VaapiVideoDecoder"' > /etc/chromium.d/aube

# Services
systemctl enable NetworkManager lightdm ssh aube-firstboot.service
systemctl set-default graphical.target
plymouth-set-default-theme -R spinner || true
systemctl disable ModemManager 2>/dev/null || true

# Thème par défaut GTK et dock
mkdir -p /etc/lightdm/lightdm.conf.d
cat > /etc/lightdm/lightdm.conf.d/50-aube.conf <<EOD
[Seat:*]
greeter-session=lightdm-gtk-greeter
user-session=xfce
EOD
update-alternatives --set x-www-browser /usr/bin/chromium 2>/dev/null || true
xdg-settings --list >/dev/null 2>&1 || true
chown -R "$USERNAME_:$USERNAME_" "/home/$USERNAME_"
cp -rT /etc/skel "/home/$USERNAME_" && chown -R "$USERNAME_:$USERNAME_" "/home/$USERNAME_"

apt-get clean; rm -rf /var/lib/apt/lists/* /var/cache/apt/*.bin
