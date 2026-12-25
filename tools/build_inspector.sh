#!/bin/sh
# Builds the road inspector for the computer it runs on (not for the game): tools/build_inspector.sh [output]
cd "$(dirname "$0")/.." || exit 1
mkdir -p out
OUT=${1:-out/road_inspector}
Z=third_party/zstd/lib
for f in $Z/common/*.c $Z/decompress/*.c; do
    o=out/zstd_$(basename "$f" .c).o
    [ -e "$o" ] || cc -O2 -DZSTD_DISABLE_ASM=1 -I$Z -c "$f" -o "$o" || exit 1
done
c++ -std=c++20 -O3 -march=native -fno-math-errno -Isrc -I$Z tools/road_inspector.cpp src/world/map/*.cpp out/zstd_*.o -lpthread -o "$OUT"
