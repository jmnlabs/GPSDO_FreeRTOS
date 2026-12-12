#!/usr/bin/env bash
# run.sh - build the firmware's own flash ring core (gpsdo_flash_ring_core.c)
# against a RAM-backed NOR sector and run ring_test.c (build 65).
#   tools/flashring/run.sh [other-tree]
# With a second tree it runs that one first, for comparison (a build before 65
# fails the wrap checks: it has no FR_TYPES, so it gets 3 from here). Exit
# status 1 if this tree fails. Builds in a temporary directory.
set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
gpsdo_find_tree() {
    local d="$1"
    for _ in 1 2 3 4 5; do
        [ -f "$d/GPSDO_FreeRTOS.ino" ] && { (cd "$d" && pwd); return 0; }
        [ -f "$d/GPSDO_FreeRTOS/GPSDO_FreeRTOS.ino" ] && { (cd "$d/GPSDO_FreeRTOS" && pwd); return 0; }
        d="$d/.."
    done
    echo "no GPSDO_FreeRTOS.ino found above $1" >&2
    return 1
}
TREE="$(gpsdo_find_tree "$HERE")" || exit 1
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
CC="${CC:-gcc}"
run() {                                     # $1 = sketch dir, $2 = tag
    local x=""                              # a tree before build 65 has no FR_TYPES
    grep -q "define FR_TYPES" "$1/gpsdo_flash_ring_core.h" || x="-DFR_TYPES=3u"
    $CC -std=c99 -O1 -w $x -I"$1" -o "$WORK/t_$2" "$HERE/ring_test.c" "$1/gpsdo_flash_ring_core.c" \
        || { echo "flashring: build failed for $1"; return 2; }
    echo "$1"
    "$WORK/t_$2"
}
if [ $# -ge 1 ]; then
    OTHER="$(gpsdo_find_tree "$1")" || exit 1
    run "$OTHER" other; echo
fi
run "$TREE" tree
