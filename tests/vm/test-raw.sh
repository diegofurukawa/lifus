# Drives: a.img of 2 GB, b.img of 100 MB
image=/iso/Linux/Debian/debian-13.7.0-amd64-netinst.iso
size=$(stat -c %s $image)
job $image /dev/sda mode=raw && check "drive equals image" cmp -n $size $image /dev/sda
refuse too-large $image /dev/sdb mode=raw
head -c 50000001 $image > /tmp/small.img
for format in gz xz zst bz2 zip; do
	case $format in
		gz) gzip -k /tmp/small.img;; xz) xz -0k /tmp/small.img;; zst) zstd -q /tmp/small.img;; bz2) bzip2 -k /tmp/small.img;;
		zip) (cd /tmp && zip -q small.img.zip small.img);;
	esac
	chmod 644 /tmp/small.img.*
	job /tmp/small.img.$format /dev/sdb && check "$format unpacked" cmp -n 50000001 /tmp/small.img /dev/sdb
	rm /tmp/small.img.$format
done
(cat /tmp/small.img /tmp/small.img /tmp/small.img | gzip -1) > /tmp/large.img.gz
refuse too-large /tmp/large.img.gz /dev/sdb
head -c 20000000 /tmp/large.img.gz > /tmp/broken.img.gz
refuse image /tmp/broken.img.gz /dev/sdb

# Saving a drive
su tester -c "mkdir /home/tester/out"
job save /dev/sdb to=/home/tester/out/drive.img && check "saved image" cmp /home/tester/out/drive.img /dev/sdb
[ "$(stat -c %u /home/tester/out/drive.img)" = 1000 ] && ok "file of the user" || bad "file of the user"
job save /dev/sdb to=/home/tester/out/drive.img.zst && zstd -qd /home/tester/out/drive.img.zst -o /tmp/back.img && check "saved zst" cmp /tmp/back.img /dev/sdb
refuse output save /dev/sdb to=/root/drive.img
check "nothing left in /run" sh -c '! ls -d /run/lifus-*'
