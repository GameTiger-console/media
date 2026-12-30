#!/bin/sh
# Builds and runs the tests of Media on this computer. Needs a C++ compiler.
# Usage: run.sh [folder for screenshots]
set -e
cd "$(dirname "$0")/.."
BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT
FLAGS="-std=c++17 -O1 -g -Wall -fsanitize=address,undefined -fno-sanitize-recover=all"
SAVES="-DSAVE_AREA_SIZE=65536 -DGAME_SAVE_AREA_SIZE=1114112 -DROM_AREA_SIZE=5111808"
INCLUDES="-Isrc -Iassets -Isdk/tests/host -Isdk/src -Isdk/assets -Isdk/third_party"

wait_all() {
    result=0
    for pid in "$@"; do
        wait "$pid" || result=1
    done
    return $result
}

for file in ff ffunicode; do
    ${CC:-cc} -O1 -g -DFF_USE_MKFS=1 -c sdk/third_party/fatfs/$file.c -o "$BUILD/$file.o" &
    PIDS="$PIDS $!"
done
for file in drivers/sdcard engine/storage; do
    ${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 $INCLUDES -c sdk/src/$file.cpp -o "$BUILD/$(basename $file).o" &
    PIDS="$PIDS $!"
done
${CXX:-c++} $FLAGS $SAVES -DFF_USE_MKFS=1 $INCLUDES -c tests/video_test.cpp -o "$BUILD/video_test.o" &
PIDS="$PIDS $!"
# Unpacks videos with the decoder of the player, see tools/video_frames.cpp
${CXX:-c++} $FLAGS -Isrc -Isdk/src tools/video_frames.cpp src/engine/video.cpp -o "$BUILD/video_frames" &
PIDS="$PIDS $!"
wait_all $PIDS
${CXX:-c++} $FLAGS "$BUILD/video_test.o" "$BUILD/sdcard.o" "$BUILD/storage.o" "$BUILD/ff.o" "$BUILD/ffunicode.o" -o "$BUILD/video_test"
"$BUILD/video_test"
echo "All tests of Media passed"

if [ -n "$1" ]; then
    mkdir -p "$1"
    "$BUILD/video_test" "$1"
fi
