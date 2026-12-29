# Drives: a.img of 1 GB, b.img of 1 GB as hard drive
image=/iso/Linux/Debian/debian-13.7.0-amd64-netinst.iso
refuse protected format /dev/sdb fs=fat32
job format /dev/sdb fs=ext4 harddrive=1
refuse changed format /dev/sda sequence=999
lifus-job format /dev/sda > /tmp/other.json; sed -i 's/TEST0/TEST9/' /tmp/other.json
(cat /tmp/other.json; sleep 3) | lifus-helper | grep -q '"code":"changed"' && ok "another serial number" || bad "another serial number"

job format /dev/sda fs=ext4
udevadm settle
mkdir -p /media/tester/A /data
mount /dev/sda1 /data
refuse protected format /dev/sda
umount /data
# The image is on the drive that would be erased.
mount /dev/sda1 /media/tester/A
head -c 20000000 $image > /media/tester/A/small.iso; chmod 644 /media/tester/A/small.iso
sync
sed "s|\"kind\":[0-9]*,\"path\":\"\"|\"kind\":3,\"path\":\"/media/tester/A/small.iso\"|" /tmp/job.json > /tmp/self.json
(cat /tmp/self.json; sleep 2) | lifus-helper > /tmp/report.json
grep -q '"code":"protected"' /tmp/report.json && ok "image on the same drive" || { bad "image on the same drive"; tail -2 /tmp/report.json; }
check "still mounted after the refusal" mountpoint /media/tester/A
# A program uses the drive.
(cd /media/tester/A && exec sleep 30) &
user=$!
sleep 0.3
refuse busy format /dev/sda fs=fat32
kill $user; wait $user 2>/dev/null
job format /dev/sda fs=fat32
mountpoint -q /media/tester/A && bad "unmounted" || ok "unmounted"
# Swap
udevadm settle; mkswap /dev/sda1 && swapon /dev/sda1
refuse protected format /dev/sda; swapoff /dev/sda1
# A file that only root may read
cp $image /root/secret.iso 2>/dev/null; chmod 600 /root/secret.iso
lifus-job /root/secret.iso /dev/sda mode=raw > /tmp/secret.json
(cat /tmp/secret.json; sleep 3) | lifus-helper | grep -q '"code":"image-open"' && ok "file of root" || bad "file of root"
rm /root/secret.iso

# Cancelling
start $image /dev/sda mode=raw
for i in $(seq 100); do grep -q '"step":1' /tmp/report.json && break; sleep 0.05; done
exec 9>&-
wait $helper
grep -q '"code":"cancelled"' /tmp/report.json && ok "cancelled" || { bad "cancelled"; tail -3 /tmp/report.json; }
job format /dev/sda fs=fat32
# Unplugging
start $image /dev/sda mode=raw
for i in $(seq 100); do grep -q '"step":1' /tmp/report.json && break; sleep 0.05; done
echo 1 > /sys/block/sda/device/delete
finish
tail -1 /tmp/report.json | cut -c1-300
grep -qE '"code":"unplugged"' /tmp/report.json && ok "unplugged" || bad "unplugged"
check "nothing left in /run" sh -c '! ls -d /run/lifus-*'
