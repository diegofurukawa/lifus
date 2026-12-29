set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME "lifus")
set(CPACK_PACKAGE_VENDOR "diegofurukawa")
set(CPACK_PACKAGE_CONTACT "diegofurukawa <53219860+diegofurukawa@users.noreply.github.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/diegofurukawa/lifus")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Creates bootable USB drives for Windows and Linux")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
"Writes Windows and Linux images to USB drives, removes the hardware
requirements of Windows 11, creates Windows To Go and FreeDOS drives and
formats, checks and saves drives.
LiFus follows the methods of Rufus but is not a version of it.")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION "admin")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# The programs the helper starts, and on Ubuntu 22.04 the part of Qt that opens windows.
# Libraries are found by dpkg-shlibdeps.
set(CPACK_DEBIAN_PACKAGE_DEPENDS
	"qt6-qpa-plugins | libqt6gui6 (>= 6.3), pkexec | policykit-1, util-linux, fdisk, dosfstools, ntfs-3g, exfatprogs, e2fsprogs")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "udisks2, qt6-wayland, qt6-xdgdesktopportal-platformtheme, qt6-translations-l10n, xdg-desktop-portal, ca-certificates")
set(CPACK_STRIP_FILES ON)
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
include(CPack)
