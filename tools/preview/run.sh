#!/bin/bash
# Opens the interface with made up data on this desktop. Only Docker and X11 (or XWayland) are required.
# Usage: tools/preview/run.sh [state] [--dark|--light] [--lang en], after tools/preview/shots.sh has built it.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
auth=()
if [[ -n "${XAUTHORITY:-}" ]]; then
	auth=(-v "$XAUTHORITY:/tmp/xauthority:ro" -e XAUTHORITY=/tmp/xauthority)
fi
docker run --rm --user "$(id -u):$(id -g)" --hostname "$(hostname)" -e HOME=/tmp -e DISPLAY="$DISPLAY" -e QT_QPA_PLATFORM=xcb \
	-v /tmp/.X11-unix:/tmp/.X11-unix "${auth[@]}" -v "$root:/src:ro" \
	lifus-dev /src/build/preview/lifus-preview "$@"
