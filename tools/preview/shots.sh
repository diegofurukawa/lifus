#!/bin/bash
# Creates pictures of every state of the interface in build/shots. Only Docker is required.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
if [[ "${1:-}" != --inside ]]; then
	mkdir -p "$root/build/shots"
	docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$root:/src" \
		lifus-dev bash /src/tools/preview/shots.sh --inside
	exit
fi

out=/src/build/shots
bin=/src/build/preview
cmake -S /src -B "$bin" -GNinja -DCMAKE_BUILD_TYPE=Release -DBUILD_PREVIEW=ON
ninja -C "$bin" lifus-preview

export QT_QPA_PLATFORM=offscreen XDG_RUNTIME_DIR=/tmp/runtime
mkdir -m 700 -p "$XDG_RUNTIME_DIR"
shot() { echo "$2 --shot $out/$1.png"; }
{
	for theme in light dark; do
		for state in empty unplugged windows togo advanced linux pop pop-advanced pop-files pop-files-advanced format freedos too-small writing done error confirm confirm-hdd confirm-silent confirm-several silent several writing-several menu; do
			shot "$state-$theme" "$state --$theme"
		done
	done
	shot wide-light "windows --light --size 980x640"
	shot wide-dark "linux --dark --size 980x640"
	for state in windows linux advanced writing error; do shot "en-$state" "$state --light --lang en"; done
} | xargs -P 8 -L 1 "$bin/lifus-preview"
for state in windows linux; do
	QT_SCALE_FACTOR=2 "$bin/lifus-preview" "$state" --dark --shot "$out/2x-$state.png"
done
echo "$(ls "$out" | wc -l) pictures in build/shots"
