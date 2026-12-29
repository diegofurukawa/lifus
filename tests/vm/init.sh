#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs in the virtual machine. It behaves like a desktop: udev is active and may look at the drives.
mount -t tmpfs tmpfs /run
mount -t tmpfs tmpfs /tmp
mount -t 9p -o trans=virtio,version=9p2000.L,msize=1048576,cache=loose,ro images /iso
mount -t 9p -o trans=virtio,version=9p2000.L,msize=1048576,access=any work /results
/lib/systemd/systemd-udevd --daemon
udevadm trigger; udevadm settle
modprobe -a usb-storage uas loop fuse ntfs3 udf isofs vfat nls_utf8 nls_iso8859-1 exfat 2>/dev/null
if [ "$(cat /sys/block/vdb/size)" -gt 0 ]; then mkfs.ext4 -q /dev/vdb && mount /dev/vdb /var/tmp; else mount -t tmpfs tmpfs /var/tmp; fi
drives=$(cat /results/drives)
# The kernel looks at the drives at the same time, so their names may be mixed up.
ordered() {
	local number=0 letter
	for letter in a b c d e f; do
		[ $number -lt "$drives" ] || return 0
		udevadm info -q property -n /dev/sd$letter 2>/dev/null | grep -q "^ID_SERIAL_SHORT=TEST$number\$" || return 1
		number=$((number + 1))
	done
}
# Plugs the drives in one after the other, so that the kernel names them in this order.
connect() {
	local number port ports=()
	for number in $(seq 0 $((drives - 1))); do
		port=$(grep -lx "TEST$number" /sys/bus/usb/devices/*/serial | head -1)
		ports+=("${port%/serial}")
	done
	for port in "${ports[@]}"; do echo 0 > "$port/authorized"; done
	for number in $(seq 0 $((drives - 1))); do
		echo 1 > "${ports[number]}/authorized"
		for i in $(seq 50); do [ "$(ls -d /sys/block/sd* 2>/dev/null | wc -l)" -gt "$number" ] && break; sleep 0.1; done
	done
}
for try in $(seq 5); do
	for i in $(seq 50); do [ "$(ls -d /sys/block/sd* 2>/dev/null | wc -l)" -ge "$drives" ] && break; sleep 0.2; done
	udevadm settle
	ordered && break
	connect
done
ordered || echo "FAIL the drives have the wrong names" > /results/order.txt
export LC_ALL=C.UTF-8 PATH=/src/build/dev:$PATH PKEXEC_UID=1000 HOME=/root

# Jobs that run at the same time need a subshell and a folder of their own here.
export JOB_TMP=/tmp
# Starts a job and leaves it running. Usage: start <arguments of lifus-job>. Closing descriptor 9 cancels it.
start() {
	lifus-job "$@" > $JOB_TMP/job.json || return 1
	rm -f $JOB_TMP/input; mkfifo $JOB_TMP/input
	lifus-helper < $JOB_TMP/input > $JOB_TMP/report.json &
	helper=$!
	exec 9> $JOB_TMP/input
	cat $JOB_TMP/job.json >&9
}
# Waits for the job. Returns its exit code.
finish() {
	wait $helper; local code=$?
	exec 9>&-
	return $code
}
# Fails the test unless the job succeeds.
job() {
	start "$@" && finish && ok "job $*" || { bad "job $*"; grep -v '"event":"progress"' $JOB_TMP/report.json | tail -12 | cut -c1-1500; return 1; }
}
# Fails the test unless the job ends with this error. Usage: refuse <code> <arguments of lifus-job>
refuse() {
	local expected=$1; shift
	start "$@"; finish
	local actual; actual=$(sed -n 's/.*"code":"\([^"]*\)".*"event":"error".*/\1/p' $JOB_TMP/report.json)
	[ "$actual" = "$expected" ] && ok "refused with $expected: $*" || { bad "expected $expected, got '$actual': $*"; tail -3 $JOB_TMP/report.json | cut -c1-900; }
}
ok() { echo "PASS $*"; }
bad() { echo "FAIL $*"; }
# Usage: check <description> <command>...
check() { local text=$1; shift; if "$@" > $JOB_TMP/check.log 2>&1; then ok "$text"; else bad "$text"; tail -5 $JOB_TMP/check.log; fi; }
export -f start finish job refuse ok bad check
{ time bash /results/script.sh; } > /results/result.txt 2>&1
sync
umount /results
echo o > /proc/sysrq-trigger
sleep 5
