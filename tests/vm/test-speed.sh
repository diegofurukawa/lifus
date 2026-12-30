# Drives: a.img of 15 GB
# Tells how long each step takes and how much memory the cache takes at most, with the limits of Pop!_OS for waiting data.
# Set VM_MEMORY=6G, so that the cache has room to grow.
IMAGE=${IMAGE:-$(ls /iso/WinPE*Strelec*.iso | head -1)}
# The image is read from a disk, like on a real PC, and not through the folder that is shared with the virtual machine.
cp "$IMAGE" /var/tmp/image.iso && IMAGE=/var/tmp/image.iso; sync
sysctl -qw vm.dirty_background_bytes=134217728 vm.dirty_bytes=268435456
# On a desktop the helper runs in the memory group of the session. The kernel limits waiting data by the cache of that group.
if [ "${GROUP:-1}" = 1 ]; then
	mount -t cgroup2 none /sys/fs/cgroup 2>/dev/null
	echo "+memory +io" > /sys/fs/cgroup/cgroup.subtree_control
	mkdir /sys/fs/cgroup/session && echo $$ > /sys/fs/cgroup/session/cgroup.procs
fi
echo 3 > /proc/sys/vm/drop_caches
value() { sed -n "s/^$1: *\([0-9]*\) kB/\1/p" /proc/meminfo; }
before=$(value Cached)
start "$IMAGE" /dev/sda verify=0
cached=0; stepcache=0; dirty=0; step=; since=$(date +%s%N); began=$since; ntfs=0
while kill -0 $helper 2>/dev/null; do
	now=$(grep -o '"text":"Step: [a-z]*' /tmp/report.json | tail -1 | sed 's/.*: //')
	if [ "$now" != "$step" ]; then
		time=$(date +%s%N); [ -n "$step" ] && echo "$step: $(((time - since) / 1000000)) ms, cache $((stepcache / 1024)) MB"
		step=$now; since=$time; stepcache=0
	fi
	this=$(($(value Cached) + $(value Buffers) - before)); [ $this -gt $cached ] && cached=$this
	[ $this -gt $stepcache ] && stepcache=$this
	this=$(($(value Dirty) + $(value Writeback))); [ $this -gt $dirty ] && dirty=$this
	process=$(pgrep -x ntfs-3g | head -1)
	[ -n "$process" ] && ntfs=$(awk '{print ($14 + $15) * 10}' /proc/$process/stat 2>/dev/null || echo $ntfs)
	sleep 0.1
done
echo "$step: $((($(date +%s%N) - since) / 1000000)) ms, cache $((stepcache / 1024)) MB"
finish && ok "job" || { bad "job"; grep -v '"event":"progress"' /tmp/report.json | tail -5 | cut -c1-800; }
grep -o "[^\"]*through the cache" /tmp/report.json
echo "all: $((($(date +%s%N) - began) / 1000000)) ms, ntfs-3g: $ntfs ms of CPU, cache: at most $((cached / 1024)) MB more, waiting data: at most $((dirty / 1024)) MB"
