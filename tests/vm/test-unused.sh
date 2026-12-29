# Drives: skip.img:1500M full.img:1500M
cd /var/tmp && mkdir files && cp -r /usr/share/doc files/ && head -c 50M /dev/urandom > files/data
truncate -s 900M part.img && mke2fs -q -t ext4 -d files part.img && truncate -s 1G disk.img
printf 'start=2048, size=65536, type=c, bootable\nstart=67584, size=1843200, type=83\n' | sfdisk -q disk.img
dd if=part.img of=disk.img bs=1M seek=33 conv=notrunc,sparse status=none
for drive in sda sdb; do yes "old data" | dd of=/dev/$drive bs=1M count=1100 iflag=fullblock status=none & done; wait
compare() {
	udevadm settle
	check "$1 is healthy" fsck.ext4 -fn /dev/${1}2
	mkdir -p /tmp/$1.mnt; mount -o ro /dev/${1}2 /tmp/$1.mnt
	check "$1 holds the files" diff -r --no-dereference -x lost+found files /tmp/$1.mnt
	umount /tmp/$1.mnt
}
job disk.img /dev/sda mode=raw skip=1; grep -o '"text":"\(Free\|Writing\|The drive\)[^"]*' /tmp/report.json; compare sda
check "skipped most of it" sh -c '[ "$(sed -n "s/.*Writing \([0-9]*\) bytes.*/\1/p" /tmp/report.json)" -lt 400000000 ]'
job disk.img /dev/sdb mode=raw skip=0; compare sdb
check "a full copy is identical" cmp -n $((1 << 30)) disk.img /dev/sdb
