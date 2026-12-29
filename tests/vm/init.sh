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
drives=$(cat /results/drives)
for i in $(seq 50); do [ "$(ls -d /sys/block/sd* 2>/dev/null | wc -l)" -ge "$drives" ] && break; sleep 0.2; done
udevadm settle
export LC_ALL=C.UTF-8 PATH=/src/build/dev:$PATH PKEXEC_UID=1000 HOME=/root

# Starts a job and leaves it running. Usage: start <arguments of lifus-job>. Closing descriptor 9 cancels it.
start() {
	lifus-job "$@" > /tmp/job.json || return 1
	rm -f /tmp/input; mkfifo /tmp/input
	lifus-helper < /tmp/input > /tmp/report.json &
	helper=$!
	exec 9> /tmp/input
	cat /tmp/job.json >&9
}
# Waits for the job. Returns its exit code.
finish() {
	wait $helper; local code=$?
	exec 9>&-
	return $code
}
# Fails the test unless the job succeeds.
job() {
	start "$@" && finish && ok "job $*" || { bad "job $*"; grep -v '"event":"progress"' /tmp/report.json | tail -12 | cut -c1-1500; return 1; }
}
# Fails the test unless the job ends with this error. Usage: refuse <code> <arguments of lifus-job>
refuse() {
	local expected=$1; shift
	start "$@"; finish
	local actual; actual=$(sed -n 's/.*"code":"\([^"]*\)".*"event":"error".*/\1/p' /tmp/report.json)
	[ "$actual" = "$expected" ] && ok "refused with $expected: $*" || { bad "expected $expected, got '$actual': $*"; tail -3 /tmp/report.json | cut -c1-900; }
}
ok() { echo "PASS $*"; }
bad() { echo "FAIL $*"; }
# Usage: check <description> <command>...
check() { local text=$1; shift; if "$@" > /tmp/check.log 2>&1; then ok "$text"; else bad "$text"; tail -5 /tmp/check.log; fi; }
export -f start finish job refuse ok bad check
{ time bash /results/script.sh; } > /results/result.txt 2>&1
sync
umount /results
echo o > /proc/sysrq-trigger
sleep 5
