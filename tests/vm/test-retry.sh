# Drives: flaky.img:512M:flaky dead.img:512M:dead worn.img:512M:worn
head -c 300M /dev/urandom > /var/tmp/random.img
echo "start=2048, type=83" | sfdisk -q /var/tmp/random.img
job /var/tmp/random.img /dev/sda mode=raw && check "repeated the write" grep -q "trying again" /tmp/report.json
grep -o '"text":"[^"]*trying again[^"]*' /tmp/report.json | head -3
check "the drive holds the image" cmp -n $((300 << 20)) /var/tmp/random.img /dev/sda
refuse drive /var/tmp/random.img /dev/sdb mode=raw
check "gave up after five times" grep -q "trying again (5 of 5)" /tmp/report.json
refuse verify /var/tmp/random.img /dev/sdc mode=raw
check "tells the place" grep -q "\"position\":\"$((200 << 20))\"" /tmp/report.json
