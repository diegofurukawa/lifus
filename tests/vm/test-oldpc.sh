# Drives: win.img:6G dos.img:512M linux.img:2G both.img:6G
IMAGE=$(ls /iso/WinPE*Strelec*.iso | head -1)
LINUX=$(ls /iso/ventoy*.iso | head -1)
table() { sfdisk -d $1 | grep -oE 'start= *[0-9]+, size= *[0-9]+, type=[0-9a-f]+' | tr -d ' ' | tr '\n' ' '; }
# Usage: layout <drive> <starts and types that are expected>
layout() { local actual; actual=$(table $1 | sed -E 's/start=([0-9]+),size=[0-9]+,type=/\1:/g; s/ $//'); echo "$1 $(table $1)"; check "layout of $1" [ "$(echo "$actual" | sed -E 's/(^| )[0-9]{5,}:/\1end:/g')" = "$2" ]; }
write() {
	export JOB_TMP=/tmp/$(basename $2); mkdir -p $JOB_TMP
	job "$@"
}
(write "$IMAGE" /dev/sda scheme=mbr biosonly=1 oldbios=1 && layout /dev/sda "128:7 end:ea" && check "NTFS is clean" ntfsfix -n /dev/sda1) &
(write freedos /dev/sdb oldbios=1 && layout /dev/sdb "128:c end:ea" && check "FAT is clean" fsck.fat -n /dev/sdb1) &
(write "$LINUX" /dev/sdc oldbios=1 && layout /dev/sdc "2048:c end:ea" && check "FAT is clean" fsck.fat -n /dev/sdc1) &
(write "$IMAGE" /dev/sdd scheme=mbr && layout /dev/sdd "2048:7 end:ef") &
wait
