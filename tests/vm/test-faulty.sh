# Drives: fake.img:1G:fake short.img:1G:short worn.img:512M:worn
# Usage: value <name> <expected>
value() { grep -q "\"$1\":\"$2\"" /tmp/report.json && ok "reports $1 $2" || { bad "reports $1 $2"; tail -1 /tmp/report.json; }; }
refuse fake-size format /dev/sda fs=exfat badblocks=1; value size $((256 << 20))
refuse fake-size format /dev/sdb fs=exfat badblocks=1; value size $((256 << 20))
refuse bad-blocks format /dev/sdc fs=exfat badblocks=1; value count 2
