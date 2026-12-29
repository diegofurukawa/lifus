#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Creates the boot loader for PCs with BIOS. All modules are part of core.img, so nothing has to be copied to the drive.
# Usage: create-grub.sh <folder of the GRUB modules for i386-pc> <output folder>
set -e
modules=$1
output=$2
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$output/memdisk/boot/grub"
cp "$here/grub/grub.cfg" "$output/memdisk/boot/grub/grub.cfg"
tar --format=ustar --owner=0 --group=0 --mtime=@0 -C "$output/memdisk" -cf "$output/memdisk.tar" boot
grub-mkimage -O i386-pc -d "$modules" -o "$output/core.img" -c "$here/grub/early.cfg" \
	-m "$output/memdisk.tar" -p '(,msdos1)/boot/grub' \
	biosdisk memdisk tar part_msdos part_gpt fat ntfs exfat ext2 iso9660 udf \
	normal configfile syslinuxcfg linux linux16 ntldr freedos chain boot multiboot multiboot2 \
	loopback search search_fs_file search_fs_uuid search_label test true echo sleep read regexp \
	loadenv ls cat halt reboot minicmd help keystatus probe cpuid date datetime \
	gzio xzio lzopio squash4 all_video vbe vga video video_bochs video_cirrus gfxterm gfxterm_background gfxmenu font \
	png jpeg tga terminal terminfo password_pbkdf2 play disk hdparm lspci
# For old BIOSes the partition starts at 64 KiB, so this one can only do the bare minimum.
grub-mkimage -O i386-pc -d "$modules" -o "$output/core-small.img" -c "$here/grub/small.cfg" -p '(,msdos1)/' \
	biosdisk part_msdos ntfs fat ntldr freedos boot
test "$(stat -c %s "$output/core-small.img")" -le 65024
cp "$modules/boot.img" "$output/boot.img"
# The image has to fit between the partition table and the first partition at 1 MiB.
test "$(stat -c %s "$output/core.img")" -lt 1048064
