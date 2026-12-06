#!/bin/bash -e
# Installs Vetra (files/dist = build/dist, files/rootfs = os/rootfs) and makes the boot silent.

# Libraries our binaries link against, as resolved by tools/build-dist.sh.
on_chroot <<CHROOT
apt-get install -y --no-install-recommends $(tr '\n' ' ' < files/dist-packages.txt)
CHROOT

cp -a files/dist/. "${ROOTFS_DIR}/"
cp -a files/rootfs/. "${ROOTFS_DIR}/"
chmod 440 "${ROOTFS_DIR}/etc/sudoers.d/vetra"

on_chroot <<CHROOT
ldconfig
# pi-gen gives the first user password-less sudo for everything. The vetra user runs the
# network-facing phone engines, so it gets only /usr/lib/vetra/vetra-helper (etc/sudoers.d/vetra).
rm -f /etc/sudoers.d/010_pi-nopasswd
gpasswd -d vetra sudo || true
usermod -aG video,render,input,audio,bluetooth,plugdev,netdev vetra
# The menu replaces the text console: no login prompt on tty1, nothing printed on screen.
systemctl disable getty@tty1.service
systemctl mask getty@tty1.service
systemctl enable vetra-firstboot.service vetra-shell.service vetra-carplay.service vetra-aa.service
systemctl enable bluetooth.service avahi-daemon.service NetworkManager.service
loginctl enable-linger vetra || true
plymouth-set-default-theme vetra
update-initramfs -u
CHROOT

# Quiet boot: no rainbow square, no kernel text, no blinking cursor, splash from the initramfs.
CONFIG="${ROOTFS_DIR}/boot/firmware/config.txt"
sed -i 's/^dtoverlay=vc4-kms-v3d.*/dtoverlay=vc4-kms-v3d,noaudio/' "$CONFIG"
cat >> "$CONFIG" <<CFG

# --- Vetra OS
disable_splash=1
avoid_warnings=1
dtparam=audio=on
CFG

CMDLINE="${ROOTFS_DIR}/boot/firmware/cmdline.txt"
sed -i 's/ console=tty1//; s/ quiet//; s/ splash//' "$CMDLINE"
sed -i 's/$/ console=tty3 quiet splash loglevel=0 logo.nologo vt.global_cursor_default=0 systemd.show_status=false rd.udev.log_level=0 plymouth.ignore-serial-consoles/' "$CMDLINE"
