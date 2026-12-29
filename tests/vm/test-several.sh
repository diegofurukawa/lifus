# Drives: a.img:4G b.img:4G dead.img:512M:dead c.img:2G:slow d.img:2G:slow
# One job for several drives, of which one fails, and cancelling all of them.
head -c 300M /dev/urandom > /var/tmp/random.img
echo "start=2048, type=83" | sfdisk -q /var/tmp/random.img
result() { grep "\"drive\":\"$1\"" $JOB_TMP/report.json | sed -n 's/.*"event":"done".*/done/p;s/.*"code":"\([^"]*\)".*"event":"error".*/\1/p'; }
expect() { [ "$(result "$1")" = "$2" ] && ok "$1 ended with $2" || { bad "$1 ended with '$(result "$1")' instead of $2"; grep "$1" $JOB_TMP/report.json | grep -v progress | tail -3 | cut -c1-600; }; }

start /var/tmp/random.img /dev/sda,/dev/sdb,/dev/sdc mode=raw
finish && bad "the whole job tells of the failure" || ok "the whole job tells of the failure"
expect /dev/sda done; expect /dev/sdb done; expect /dev/sdc drive
for drive in a b; do check "sd$drive holds the image" cmp -n $((300 << 20)) /var/tmp/random.img /dev/sd$drive; done

# Files that are put together in /var/tmp for both at the same time.
start /iso/ventoy-*-livecd.iso /dev/sda,/dev/sdb && finish && ok "files to two drives" || bad "files to two drives"
expect /dev/sda done; expect /dev/sdb done
udevadm settle
for drive in a b; do check "sd$drive is in order" fsck.fat -n /dev/sd${drive}1; done
[ "$(grep -c 'Putting the files together' /tmp/report.json)" = 2 ] && ok "both used /var/tmp" || bad "both used /var/tmp"

start /var/tmp/random.img /dev/sdd,/dev/sde mode=raw
for i in $(seq 100); do [ "$(grep -c '"text":"Step: write"' /tmp/report.json)" = 2 ] && break; sleep 0.1; done
sleep 3
before=$(date +%s%N); exec 9>&-; wait $helper; time=$((($(date +%s%N) - before) / 1000000))
[ $time -lt 4000 ] && ok "cancelled after $time ms" || bad "cancelled after $time ms"
expect /dev/sdd cancelled; expect /dev/sde cancelled
check "no job is left" sh -c '! pgrep -x lifus-helper'

# The same drive twice would be written by two jobs at a time.
lifus-job /var/tmp/random.img /dev/sda,/dev/sda mode=raw > /tmp/job.json
lifus-helper < /tmp/job.json > /tmp/report.json; grep -q '"code":"internal"' /tmp/report.json && ok "refused the same drive twice" || bad "refused the same drive twice"
