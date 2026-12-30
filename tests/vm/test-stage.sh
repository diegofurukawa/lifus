# Drives: old.img of 15 GB that is full of old data at the places that are used.
# Set IMAGE and LINUX in the script to other images if needed.
IMAGE=$(ls /iso/WinPE*Strelec*.iso | head -1)
LINUX=$(ls /iso/ventoy*.iso | head -1)
bar() { grep -o '"event":"progress".*' /tmp/report.json | sed 's/.*"step":\([0-9]*\).*/\1/' | sort | uniq -c | tr '\n' ' '; echo; }
same() { # image partition type
	mkdir -p /tmp/a /tmp/b; mount -o loop,ro "$1" /tmp/a; mount -t "$3" -o ro "$2" /tmp/b
	check "files of $(basename "$1")" diff -r --no-dereference -x 'autorun.inf' -x '[[]BOOT[]]' /tmp/a /tmp/b
	umount /tmp/a /tmp/b
}
# Old data must not shine through where the file system expects zeros.
yes "old data" | dd of=/dev/sda bs=1M count=6000 iflag=fullblock conv=notrunc status=none
yes "old data" | dd of=/dev/sda bs=1M count=1000 seek=7000 iflag=fullblock conv=notrunc status=none
if job "$IMAGE" /dev/sda; then
	grep -o '"text":"\(Writing\|Putting\|The drive holds\|Files\)[^"]*' /tmp/report.json; bar
	# The kernel reads the table again once the drive is free, and the partitions are gone for a moment.
	udevadm settle
	check "NTFS is clean" ntfsfix -n /dev/sda1
	same "$IMAGE" /dev/sda1 ntfs3
	check "NTFS fills the partition" sh -c '[ $(($(blockdev --getsize64 /dev/sda1) - $(ntfsinfo -mf /dev/sda1 | sed -n "s/.*Volume Size in Clusters: //p") * 4096)) -lt 8192 ]'
	check "NTFS is not marked for a check" sh -c '! ntfsinfo -mf /dev/sda1 | grep -i "volume flags.*DIRTY"'
	ntfsinfo -mf /dev/sda1 | grep -iE "flags|size in clusters|free clusters"
fi
if job "$LINUX" /dev/sda; then
	grep -o '"text":"\(Writing\|Putting\|The drive holds\|Files\)[^"]*' /tmp/report.json; bar
	udevadm settle
	check "FAT is clean" fsck.fat -n /dev/sda1
	same "$LINUX" /dev/sda1 vfat
fi
check "nothing is left in /var/tmp" sh -c '[ -z "$(ls -A /var/tmp | grep -v lost+found)" ]'
check "no loop device is left" sh -c '[ -z "$(losetup -a)" ]'
