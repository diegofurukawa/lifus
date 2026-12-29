# Runs the tests that write to drives. Everything happens in a virtual machine with virtual drives,
# so the container needs nothing but /dev/kvm and must never be started with --privileged.
FROM lifus-dev
RUN apt-get update && apt-get install -y --no-install-recommends \
		qemu-system-x86 qemu-utils ovmf seabios swtpm swtpm-tools \
		linux-image-generic udev kmod busybox-static iproute2 \
		p7zip-full wimtools libhivex-bin libwin-hivex-perl mtools gdisk xz-utils zstd zip bzip2 \
		xdotool openbox dbus dbus-x11 policykit-1 udisks2 fuse3 qt6-qpa-plugins libgl1 xclip nbdkit nbdkit-plugin-python \
		python3 python3-pil imagemagick tesseract-ocr tesseract-ocr-por \
	&& rm -rf /var/lib/apt/lists/*
