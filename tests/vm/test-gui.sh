# Drives: a.img of 2 GB, and b.img of 2 GB for part 3. Uses the packages in build/packages, with a real desktop session, polkit and udisks.
# Usage of pictures: they are saved next to the drive images.
dpkg -i /src/build/packages/lifus_*.deb > /tmp/dpkg.log 2>&1 && ok "install the package" || { bad "install the package"; tail -5 /tmp/dpkg.log; }
mkdir -p /etc/polkit-1/localauthority/50-local.d /run/dbus /run/user/1000 /var/lib/polkit-1
printf '[test]\nIdentity=unix-user:tester\nAction=*\nResultAny=yes\nResultInactive=yes\nResultActive=yes\n' > /etc/polkit-1/localauthority/50-local.d/test.pkla
dbus-daemon --system --fork
(/usr/libexec/polkitd --no-debug || /usr/lib/policykit-1/polkitd --no-debug) > /tmp/polkitd.log 2>&1 &
/usr/libexec/udisks2/udisksd --no-debug > /tmp/udisksd.log 2>&1 &
chown tester /run/user/1000; chmod 700 /run/user/1000; mkdir -p /tmp/.X11-unix; chmod 1777 /tmp /tmp/.X11-unix
Xvfb :1 -screen 0 1100x900x24 > /dev/null 2>&1 &
sleep 2
export DISPLAY=:1
# The installed program, not the one in build/dev.
export PATH=/usr/sbin:/usr/bin:/sbin:/bin
as() { setpriv --reuid=1000 --regid=1000 --clear-groups env -u PKEXEC_UID -u LC_ALL HOME=/home/tester USER=tester XDG_RUNTIME_DIR=/run/user/1000 LANG=pt_BR.UTF-8 LANGUAGE=pt_BR "$@"; }
as openbox > /dev/null 2>&1 &
sleep 1
shot() { import -window root "/results/$1.png"; }
press() { xdotool key --delay 60 "$@"; sleep 0.4; }
window() { xdotool search --onlyvisible --name "$1" 2>/dev/null | tail -1; }
await() { for i in $(seq "$2"); do [ -n "$(window "$1")" ] && return 0; sleep 0.5; done; bad "no window '$1'"; return 1; }
# Position in the window, in parts of a thousand, so that it does not depend on the size.
at() {
	local id; id=$(window "$1"); eval "$(xdotool getwindowgeometry --shell "$id")"
	xdotool mousemove --window "$id" $((WIDTH * $2 / 1000)) $((HEIGHT * $3 / 1000)) click 1; sleep 0.8
}
run() {
	name=$1; shift
	rm -rf /home/tester/.config/lifus
	as dbus-run-session "$@" > "/tmp/$name.log" 2>&1 &
	await LiFus 30 || cat "/tmp/$name.log"
	sleep 3
}

# Reads the state of the helper and of the drive, not of the window.
idle() { for i in $(seq "$1"); do sleep 1; pgrep -x lifus-helper > /dev/null || return 0; done; bad "the helper is still running"; }
image=gparted-live-1.8.1-6-amd64.iso
as cp /iso/$image /home/tester/

confirm() { at LiFus 850 965; at "Apagar o pendrive" 780 800; sleep "$1"; }
content() { local folder; folder=$(mktemp -d); mount -o ro "$1" "$folder" && ls "$folder" | tr '\n' ' '; umount "$folder"; }
quit() { pkill -x lifus; pkill -f AppRun; sleep 1; }

confirm() { at LiFus 850 965; at "Apagar o pendrive" 780 800; sleep "$1"; }
content() { local folder; folder=$(mktemp -d); mount -o ro "$1" "$folder" && ls "$folder" | tr '\n' ' '; umount "$folder"; }
quit() { pkill -x lifus; pkill -f AppRun; sleep 1; }

part=$(cat /results/part 2>/dev/null)
if [ "$part" = 1 ]; then
	run write lifus /home/tester/$image
	confirm 3; shot gui-1-writing
	at LiFus 850 965; shot gui-2-cancel
	at "Parar agora" 860 800; idle 20; sleep 2; shot gui-3-cancelled
	quit
	run write lifus /home/tester/$image
	confirm 8; idle 90; sleep 2; shot gui-4-done
	udevadm settle
	check "the drive has the files: $(content /dev/sda1)" fsck.fat -n /dev/sda1
	at LiFus 850 965; sleep 4; shot gui-5-ejected
	[ -e /dev/sda ] && bad "the drive is still there" || ok "the drive was ejected"
	quit
elif [ "$part" = 3 ]; then
	# Two drives in one go, with a single password.
	run several lifus /home/tester/$image
	at LiFus 590 178; at LiFus 885 222; at LiFus 885 262; shot gui-f-several
	at LiFus 850 965; shot gui-g-confirm; at "Apagar os pendrives" 780 860; sleep 4; shot gui-h-writing
	[ "$(pgrep -xc lifus-helper)" = 3 ] && ok "one job for each drive" || bad "$(pgrep -xc lifus-helper) helpers"
	idle 90; sleep 2; shot gui-i-done
	udevadm settle
	for drive in a b; do check "the drive has the files: $(content /dev/sd${drive}1)" fsck.fat -n /dev/sd${drive}1; done
	at LiFus 850 965; sleep 5; shot gui-j-ejected
	ls /dev/sd[ab] > /dev/null 2>&1 && bad "the drives are still there" || ok "the drives were ejected"
	quit
else
	cp /src/build/packages/LiFus-*.AppImage /home/tester/lifus.AppImage; chown tester /home/tester/lifus.AppImage
	modprobe fuse; chmod 666 /dev/fuse
	run format /home/tester/lifus.AppImage
	at LiFus 300 715; sleep 1; shot gui-6-format
	confirm 4; idle 30; sleep 2; shot gui-7-formatted; tail -3 /tmp/format.log
	udevadm settle
	[ "$(blkid -p -s TYPE -o value /dev/sda1)" = exfat ] && ok "the AppImage formatted the drive" || bad "the AppImage did not format the drive"
	at LiFus 550 965; sleep 1
	at LiFus 45 965; press Down Return; sleep 2; shot gui-8-save
	xdotool key ctrl+a; xdotool type /home/tester/backup.img.zst; press Return; sleep 4; idle 60; sleep 2; shot gui-9-saved
	check "the drive was saved" zstd -t /home/tester/backup.img.zst
	ls -l /home/tester/backup.img.zst
	quit
	run tools lifus /home/tester/$image
	at LiFus 45 965; press Down Down Return; sleep 4; shot gui-a-checksums; press Escape
	at LiFus 180 965; shot gui-b-log; press Escape
	at LiFus 45 965; press Up Return; shot gui-c-about; press Escape
	quit
	run tools lifus
	at LiFus 640 440; sleep 3; shot gui-d-download; press Escape
	run open lifus /etc/hostname; shot gui-e-refused
fi
