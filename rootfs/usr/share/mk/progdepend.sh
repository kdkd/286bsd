#!/bin/sh
file="$1"
raw="$2"
tmp="${file}.tmp.$$"
trap 'rm -f "$raw" "$tmp"' EXIT
if [ "$3" = library ]; then
    sed 's/^[^:]*: [^ ]* */_LIB_HEADERS+=/' "$raw" > "$tmp" || exit $?
else
    sed 's/^[^:]*: /_BSD_HEADERS=/' "$raw" > "$tmp" || exit $?
fi
mv -f "$tmp" "$file"
