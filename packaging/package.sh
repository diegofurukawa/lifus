#!/bin/bash
# Runs inside the container created by build.sh.
set -euo pipefail

build=/tmp/build
appDir=/tmp/AppDir
libs=/usr/lib/x86_64-linux-gnu
plugins=()

cmake -S /src -B "$build" -GNinja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTS=ON
ninja -C "$build"
QT_QPA_PLATFORM=offscreen ctest --test-dir "$build" -j"$(nproc)" --output-on-failure
desktop-file-validate /src/packaging/lifus.desktop
xmllint --noout --nonet /src/packaging/*.policy /src/packaging/*.metainfo.xml

rm -f /out/*
(cd "$build" && cpack -G DEB)
cp "$build"/*.deb /out/

DESTDIR="$appDir" cmake --install "$build" --strip
# The .deb gets these programs from the system. The AppImage cannot rely on them.
tools="$appDir/usr/lib/lifus/tools"
mkdir -p "$tools"
for tool in lsblk sfdisk mkfs.fat mkfs.exfat mkfs.ext4 mkntfs ntfs-3g ntfsresize ntfsfix; do
	cp -L "$(PATH=/usr/sbin:/usr/bin:/sbin:/bin command -v "$tool")" "$tools/$tool"
done

export QMAKE=/usr/bin/qmake6
export EXTRA_PLATFORM_PLUGINS="libqwayland-generic.so;libqwayland-egl.so"
export EXTRA_QT_MODULES="waylandclient"
# These parts of Qt are chosen while the program runs, so the tool does not find them.
qtPlugins="$libs/qt6/plugins"
mkdir -p "$appDir/usr/plugins/platformthemes"
cp "$qtPlugins/platformthemes/libqxdgdesktopportal.so" "$appDir/usr/plugins/platformthemes/"
for folder in wayland-shell-integration wayland-decoration-client wayland-graphics-integration-client; do
	cp -r "$qtPlugins/$folder" "$appDir/usr/plugins/"
	plugins+=(--deploy-deps-only "$appDir/usr/plugins/$folder")
done
# OpenSSL is only loaded while the program runs, so it has to be named.
linuxdeploy --appdir "$appDir" --plugin qt \
	--deploy-deps-only "$appDir/usr/lib/lifus" --deploy-deps-only "$tools" \
	--deploy-deps-only "$appDir/usr/plugins/platformthemes" "${plugins[@]}" \
	--library "$libs/libssl.so.3" --library "$libs/libcrypto.so.3" \
	--desktop-file "$appDir/usr/share/applications/lifus.desktop" \
	--icon-file "$appDir/usr/share/icons/hicolor/scalable/apps/lifus.svg"
for folder in platformthemes wayland-shell-integration wayland-decoration-client wayland-graphics-integration-client; do
	for plugin in "$appDir/usr/plugins/$folder"/*; do patchelf --force-rpath --set-rpath '$ORIGIN/../../lib' "$plugin"; done
done
# Qt needs this one, but not every desktop has it. Its driver side still comes from the system.
cp -L "$libs/libOpenGL.so.0" "$appDir/usr/lib/"
# The hook asks for a GTK theme that is not part of Qt 6. The program uses the dialogs of the desktop instead.
echo '# Nothing to prepare' > "$appDir/apprun-hooks/linuxdeploy-plugin-qt-hook.sh"
# These programs are not in the usual folder, so their way to the libraries is a different one.
patchelf --force-rpath --set-rpath '$ORIGIN/..' "$appDir/usr/lib/lifus/lifus-helper"
for tool in "$tools"/*; do patchelf --force-rpath --set-rpath '$ORIGIN/../..' "$tool"; done

version="$(sed -n 's/^project(lifus .*VERSION \([0-9.]*\)).*/\1/p' /src/CMakeLists.txt)"
ARCH=x86_64 appimagetool --no-appstream --runtime-file /opt/tools/runtime-x86_64 \
	"$appDir" "/out/LiFus-$version-x86_64.AppImage"

cd /out && sha256sum ./*.deb ./*.AppImage | sed 's# \./# #' > SHA256SUMS
