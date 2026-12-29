# Drive: a.img of 2 GB
owner() { mount "$1" /mnt && stat -c %u /mnt; umount /mnt; }
for scheme in gpt mbr; do
	for fs in fat32 ntfs exfat ext4; do
		job format /dev/sda scheme=$scheme fs=$fs label="Meu Disco" || continue
		udevadm settle
		check "$scheme $fs type $(blkid -p -s TYPE -o value /dev/sda1) $(blkid -p -s LABEL -o value /dev/sda1)" sh -c \
			"blkid -p -s TYPE -o value /dev/sda1 | grep -qx $(echo $fs | sed 's/fat32/vfat/;s/exvfat/exfat/')"
		check "$scheme $fs table" sh -c "sfdisk -d /dev/sda | grep -q '^label: $(echo $scheme | sed s/mbr/dos/)'"
		case $fs in
			fat32) check "fsck" fsck.fat -n /dev/sda1;;
			ntfs) check "fsck" ntfsfix -n /dev/sda1;;
			exfat) check "fsck" fsck.exfat -n /dev/sda1;;
			ext4) check "fsck" fsck.ext4 -fn /dev/sda1; [ "$(owner /dev/sda1)" = 1000 ] && ok "belongs to the user" || bad "belongs to the user";;
		esac
	done
done
job format /dev/sda fs=ntfs cluster=65536 && check "cluster of 64 KB" sh -c "ntfsinfo -m /dev/sda1 | grep -q 'Cluster Size: 65536'"
job format /dev/sda fs=fat32 cluster=16384 && check "cluster of 16 KB" sh -c "fsck.fat -vn /dev/sda1 | grep -q '16384 bytes per cluster'"
job format /dev/sda fs=exfat badblocks=1
grep -o 'Pass 1: .*blocks' /tmp/report.json
