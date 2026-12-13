#!/bin/bash
# Use objects from the same out-of-tree qmake6 build as taskmgr.
set -eu
cd "$(dirname "$0")/.."
objects=()
for object in build/*.o; do
    [[ $object == build/main.o ]] || objects+=("$object")
done
g++ -std=c++17 -fPIC -Isrc -o build/guest-check tests/guest.cpp "${objects[@]}" \
    $(pkg-config --cflags --libs Qt6Widgets Qt6DBus Qt6Test xcb)
