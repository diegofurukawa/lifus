# Drive: slow.img of 15 GB as "slow".
IMAGE=$(ls /iso/WinPE*Strelec*.iso | head -1)
# Cancelling while the files are written to a slow drive, and without room in /var/tmp.
cancel() {
	start "$IMAGE" /dev/sda
	for i in $(seq 200); do grep -q '"text":"Step: copy"' /tmp/report.json && break; sleep 0.3; done
	sleep 12; grep '"progress"' /tmp/report.json | tail -1
	local before; before=$(date +%s%N); exec 9>&-; wait $helper
	local time=$((($(date +%s%N) - before) / 1000000))
	grep -q '"code":"cancelled"' /tmp/report.json && [ $time -lt "$1" ] && ok "cancelled after $time ms: $2" || bad "cancelled after $time ms: $2"
	check "not in use after cancelling" sh -c '! grep -q sda /proc/mounts && flock -w 5 /dev/sda true'
}
cancel 3000 staged
mount -t tmpfs tmpfs /var/tmp
cancel 15000 "without a stage"
grep -o '"text":"Writing straight[^"]*' /tmp/report.json
