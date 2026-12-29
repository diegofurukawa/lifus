#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Turns the test image into the disk of a virtual machine.
# Usage: create-guest.sh <folder for the results>
set -e
output=$(mkdir -p "$1" && cd "$1" && pwd)
container=$(docker create lifus-test)
docker export "$container" -o "$output/rootfs.tar"
docker rm "$container" > /dev/null
docker run --rm -v "$output:/out" lifus-test sh -c '
	set -e
	mkdir /tmp/root && tar -xf /out/rootfs.tar -C /tmp/root
	mkdir -p /tmp/root/src /tmp/root/iso /tmp/root/results
	useradd -R /tmp/root -m -u 1000 tester
	cat > /tmp/root/test-init <<-"END"
	#!/bin/sh
	mount -t proc proc /proc; mount -t sysfs sysfs /sys; mount -t devtmpfs dev /dev
	mkdir -p /dev/pts; mount -t devpts devpts /dev/pts
	modprobe -a 9p 9pnet_virtio xhci_pci
	mount -t 9p -o trans=virtio,version=9p2000.L,ro src /src
	exec /src/tests/vm/init.sh
	END
	chmod 755 /tmp/root/test-init
	mkdir -p /tmp/initrd/bin /tmp/initrd/dev /tmp/initrd/new
	cp /bin/busybox /tmp/initrd/bin/ && cp /lib/modules/*/kernel/drivers/block/virtio_blk.ko /tmp/initrd/
	cat > /tmp/initrd/init <<-"END"
	#!/bin/busybox sh
	/bin/busybox insmod /virtio_blk.ko
	/bin/busybox mount -t devtmpfs dev /dev
	/bin/busybox mount -t ext4 /dev/vda /new
	/bin/busybox umount /dev
	exec /bin/busybox switch_root /new /test-init
	END
	chmod 755 /tmp/initrd/init
	(cd /tmp/initrd && find . | busybox cpio -o -H newc > /out/initrd)
	cp /tmp/root/boot/vmlinuz-* /out/vmlinuz
	rm -f /out/guest.img
	mke2fs -q -t ext4 -d /tmp/root /out/guest.img 8G
	chmod 666 /out/*'
rm "$output/rootfs.tar"
