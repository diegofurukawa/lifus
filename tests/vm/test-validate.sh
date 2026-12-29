# Drives: win.img:6G linux.img:1G broken.img:1G
IMAGE=$(ls /iso/WinPE*Strelec*.iso | head -1)
LINUX=$(ls /iso/ventoy*.iso | head -1)
# Usage: write <image> <drive> <type of the file system> [option]...
write() {
	export JOB_TMP=/tmp/$(basename $2); mkdir -p $JOB_TMP/mnt
	job "$1" $2 validate=1 "${@:4}" || return
	udevadm settle; mount -t $3 -o ro ${2}1 $JOB_TMP/mnt || return
	(cd $JOB_TMP/mnt && head -1 md5sum.txt && check "sums of $2" md5sum -c --quiet md5sum.txt
		check "loader of $2 is listed" grep -qi 'boot/bootx64_original.efi$' md5sum.txt
		check "loader of $2 is in place" sh -c 'grep -q "md5sum" $(find . -ipath "./efi/boot/bootx64.efi")'
		check "$2 lists all files" [ $(find . -type f ! -iname md5sum.txt ! -ipath './efi/boot/bootx64.efi' ! -ipath './efi/boot/bootia32.efi' ! -ipath './efi/boot/bootaa64.efi' | wc -l) = $(grep -c '^[0-9a-f]\{32\}' md5sum.txt) ])
	umount $JOB_TMP/mnt
}
(write "$IMAGE" /dev/sda ntfs3) &
(write "$LINUX" /dev/sdb vfat) &
(write "$LINUX" /dev/sdc vfat verify=0
	mkdir -p /tmp/broken; mount /dev/sdc1 /tmp/broken; file=$(find /tmp/broken -name '*.cfg' | head -1); echo "changed ${file#/tmp/broken}"
	printf X | dd of="$file" conv=notrunc status=none; umount /tmp/broken) &
wait
