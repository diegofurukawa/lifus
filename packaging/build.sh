#!/bin/bash
# Builds and tests LiFus and creates the .deb and the AppImage in build/packages.
# Only Docker is required.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
output="$root/build/packages"
mkdir -p "$output"
docker build -t lifus-dev "$root/packaging"
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp \
	-v "$root:/src:ro" -v "$output:/out" \
	lifus-dev bash /src/packaging/package.sh

echo "Packages created in $output:"
ls -lh "$output"
