#!/usr/bin/env bash
# Build in a private directory so the source tree and its parent stay clean.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"
version=$(dpkg-parsechangelog -S Version)
while (( $# )); do
    case "$1" in
        --qt) export PATH="${2:?Missing Qt bin directory}:$PATH" ;;
        --version) version=${2:?Missing package version} ;;
        *) echo "Usage: $0 [--qt /path/to/qt/bin] [--version VERSION]" >&2; exit 2 ;;
    esac
    shift 2
done

dpkg --validate-version "$version"
dpkg-checkbuilddeps
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/tuxmanager7"
cp -a src debian README.md LICENSE "$work/tuxmanager7/"
(
    cd "$work/tuxmanager7"
    sed -i "1s/([^)]*)/($version)/" debian/changelog
    dpkg-buildpackage -b -us -uc
)
arch=$(dpkg --print-architecture)
name="tuxmanager7_${version#*:}_${arch}.deb"
mkdir -p packaging/output
install -m 644 "$work/$name" packaging/output/
echo "Built packaging/output/$name"
