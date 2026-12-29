# Drives for part 1: pop22.img:8G pop24.img:8G pop26.img:8G
# Drives for part 2: gpt.img:8G oldbios.img:8G raw.img:8G
# The part is read from the file "part" in the work folder. Start the drives with boot.py afterwards.
write() {
	export JOB_TMP=/tmp/$(basename $2); mkdir -p $JOB_TMP
	job "$@" || return
	grep -o '"text":"Changed[^"]*\|"text":"UEFI files[^"]*' $JOB_TMP/report.json | sed "s|^|$2 |" | head -10
}
fat() { udevadm settle; check "FAT of $1 is clean" fsck.fat -n ${1}1; }
newest=$(ls /iso/pop-os_26.04*.iso | head -1)
if [ "$(cat /results/part)" = 1 ]; then
	write "$(ls /iso/pop-os_22.04*intel*.iso | head -1)" /dev/sda mode=iso scheme=mbr && fat /dev/sda
	write "$(ls /iso/pop-os_24.04*generic*.iso | head -1)" /dev/sdb mode=iso scheme=mbr && fat /dev/sdb
	write "$newest" /dev/sdc mode=iso scheme=mbr && fat /dev/sdc
else
	write "$newest" /dev/sda mode=iso scheme=gpt && fat /dev/sda
	write "$newest" /dev/sdb mode=iso scheme=mbr oldbios=1 && fat /dev/sdb
	write "$newest" /dev/sdc mode=raw
fi
