#!/bin/sh
# segments.sh: every object in oogs.lib places its code in LIBCODE2, the second library bank, and none in LIBCODE
# (OOCLib's bank) or the program's CODE banks. It guards a file built or written into another code segment, which
# would fill that bank again without anyone seeing (oogs#21).
#
#   sh test/host/segments.sh OOCC LIB WORK
#
# OOCC is the oocc whose ar65 and od65 read the library; LIB is oogs.lib; WORK a directory the objects are taken
# out into. Each object's segment list is read by od65 --dump-segments.
#
# Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).

set -eu
oocc=$1 lib=$2 work=$3

mkdir -p "$work"                # ar65 x writes each object over the last run's
lib=$(cd "$(dirname "$lib")" && pwd)/$(basename "$lib")
mods=$(cd "$work" && "$oocc/bin/ar65" t "$lib")
[ -n "$mods" ] || { echo "segments: $lib holds no objects" >&2; exit 1; }
(cd "$work" && "$oocc/bin/ar65" x "$lib" $mods)

bad=0
for m in $mods; do
    # Each segment's name and size, a line each: "NAME SIZE".
    segs=$("$oocc/bin/od65" --dump-segments "$work/$m" |
        awk '$1 == "Name:" { gsub(/"/, "", $2); n = $2 } $1 == "Size:" { print n, $2 }')
    code=$(echo "$segs" | awk '$1 == "LIBCODE2" { print $2 }')
    code=${code:-0}
    if [ "$code" -eq 0 ]; then
        echo "segments: $m has no code in LIBCODE2" >&2
        bad=1
    fi
    # Any other code segment with bytes in it: LIBCODE, STARTUP, CODE, CODE2 and on.
    other=$(echo "$segs" | awk '$2 > 0 && ($1 == "LIBCODE" || $1 == "STARTUP" || $1 ~ /^CODE[0-9]*$/) { print $1 "=" $2 }')
    if [ -n "$other" ]; then
        echo "segments: $m has code outside LIBCODE2:" $other >&2
        bad=1
    fi
    echo "$m: LIBCODE2 $code bytes"
done
[ $bad -eq 0 ] || exit 1
echo "segments: every object's code is in LIBCODE2"
