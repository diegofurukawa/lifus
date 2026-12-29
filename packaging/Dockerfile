# Build environment for LiFus, used locally and by GitHub Actions.
# The AppImage runs on systems with at least the glibc of this base image.
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
		ca-certificates curl git g++ make cmake ninja-build file \
		qt6-base-dev libqt6svg6-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
		linguist-qt6 qt6-wayland libgl-dev libxkbcommon-dev \
		qt6-xdgdesktopportal-platformtheme fonts-inter dpkg-dev fakeroot xvfb xauth \
	&& rm -rf /var/lib/apt/lists/*

# Libraries of the parts that write, and the tools that go into the AppImage.
RUN apt-get update && apt-get install -y --no-install-recommends \
		libwim-dev libhivex-dev libarchive-dev \
		grub-pc-bin grub-common \
		fdisk dosfstools ntfs-3g exfatprogs e2fsprogs \
	&& rm -rf /var/lib/apt/lists/*

# For the tests and the check of the metadata.
RUN apt-get update && apt-get install -y --no-install-recommends zstd zip patchelf desktop-file-utils appstream libxml2-utils \
	&& rm -rf /var/lib/apt/lists/*

# AppImages cannot be mounted while building an image, so the tools are extracted.
RUN set -e; mkdir -p /opt/tools; cd /opt/tools; \
	fetch() { curl -fsSL -o "$1" "https://github.com/$2"; echo "$3  $1" | sha256sum -c -; }; \
	extract() { chmod +x "$1"; "./$1" --appimage-extract >/dev/null; mv squashfs-root "$2"; rm "$1"; ln -s "/opt/tools/$2/AppRun" "/usr/local/bin/$2"; }; \
	fetch linuxdeploy.AppImage linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage \
		c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d; \
	fetch linuxdeploy-plugin-qt.AppImage linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage \
		15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724; \
	fetch appimagetool.AppImage AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage \
		ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0; \
	fetch runtime-x86_64 AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
		2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d; \
	extract linuxdeploy.AppImage linuxdeploy; \
	extract linuxdeploy-plugin-qt.AppImage linuxdeploy-plugin-qt; \
	extract appimagetool.AppImage appimagetool; \
	chmod -R a+rX /opt/tools
