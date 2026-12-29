#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs a script as root in the virtual machine. The virtual drives are created in the work folder and stay there.
# Usage: run.sh <guest folder> <work folder> <image folder> <script> [drive.img:size:options]...
# Options: "hdd" for a drive that is not removable, "fake" for one that claims to be four times as large as it is,
# "short" for a fake one that loses the rest, "worn" for one that forgets some blocks. The first drive is /dev/sda.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
guest=$1; work=$2; images=$3; script=$4
shift 4
mkdir -p "$work"
cp "$script" "$work/script.sh"
drives=""
servers=""
number=0
for drive in "$@"; do
	name=$(echo "$drive" | cut -d: -f1); size=$(echo "$drive" | cut -d: -f2); kind=$(echo "$drive" | cut -d: -f3)
	file=/work/$name
	case "$kind" in
		fake|short|worn) file=nbd:unix:/tmp/$name.sock
			servers="$servers nbdkit -U /tmp/$name.sock python /src/tests/vm/faulty.py kind=$kind size=$size &" ;;
		*) [ -e "$work/$name" ] || truncate -s "$size" "$work/$name" ;;
	esac
	removable=on; [ "$kind" = hdd ] && removable=off
	drives="$drives -drive if=none,id=d$number,file=$file,format=raw,cache=unsafe,discard=unmap -device usb-storage,bus=xhci.0,drive=d$number,removable=$removable,serial=TEST$number"
	number=$((number + 1))
done
echo "$number" > "$work/drives"
docker run --rm --device /dev/kvm --name "lifus-vm-$(basename "$work")" \
	-v "$guest:/guest:ro" -v "$work:/work" -v "$images:/images:ro" -v "$root:/src:ro" lifus-test \
	sh -c "$servers sleep 1; exec \"\$@\"" sh timeout "${VM_TIMEOUT:-600}" qemu-system-x86_64 -enable-kvm -cpu host -m "${VM_MEMORY:-3G}" -smp 4 -nographic -no-reboot \
	-kernel /guest/vmlinuz -initrd /guest/initrd \
	-append "console=ttyS0 quiet loglevel=3 panic=-1" \
	-drive if=virtio,file=/guest/guest.img,format=raw,snapshot=on \
	-virtfs local,path=/src,mount_tag=src,security_model=none,readonly=on,multidevs=remap \
	-virtfs local,path=/images,mount_tag=images,security_model=none,readonly=on,multidevs=remap \
	-virtfs local,path=/work,mount_tag=work,security_model=none,multidevs=remap \
	-device qemu-xhci,id=xhci $drives > "$work/console.log" 2>&1 || true
cat "$work/result.txt" 2>/dev/null || tail -30 "$work/console.log"
