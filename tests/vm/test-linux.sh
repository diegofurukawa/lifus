# Drives: ubuntu.img mint.img gparted.img clonezilla.img debian.img of 8 GB each, 12 GB for ubuntu.img
write() {
	local drive=$1; shift
	job "$@" || return
	udevadm settle
	grep -o '"text":"Changed[^"]*\|"text":"Link[^"]*\|"text":"Name[^"]*\|"text":"Files:[^"]*\|"text":"UEFI files[^"]*' /tmp/report.json | head -30
	check "fsck of $drive" fsck.fat -n ${drive}1
	[ -b ${drive}2 ] && check "persistence of $drive: $(blkid -p -s LABEL -o value ${drive}2)" fsck.ext4 -fn ${drive}2
}
write /dev/sda /iso/ubuntu-26.04-desktop-amd64.iso /dev/sda persistence=3000000000
write /dev/sdb /iso/linuxmint-22.3-cinnamon-64bit.iso /dev/sdb persistence=3000000000
write /dev/sdc /iso/gparted-live-1.8.1-6-amd64.iso /dev/sdc persistence=1000000000
write /dev/sdd /iso/clonezilla-live-3.3.5-12-amd64.iso /dev/sdd persistence=1000000000
write /dev/sde /iso/debian-13.7.0-amd64-netinst.iso /dev/sde
