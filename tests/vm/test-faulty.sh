# Drives: fake.img:512M:fake short.img:512M:short worn.img:512M:worn
# Usage: value <name> <expected>
value() { grep -q "\"$1\":\"$2\"" $JOB_TMP/report.json && ok "reports $1 $2" || { bad "reports $1 $2"; tail -1 $JOB_TMP/report.json; }; }
# The drives are independent and slow, so they are checked at the same time. Usage: search <drive> <error> <name> <expected>
search() {
	export JOB_TMP=/tmp/$1; mkdir -p $JOB_TMP
	refuse $2 format /dev/$1 fs=exfat badblocks=1; value $3 $4
}
(search sda fake-size size $((128 << 20))) &
(search sdb fake-size size $((128 << 20))) &
(search sdc bad-blocks count 2) &
wait
