#!/bin/sh
file="$1"
raw="$2"
tmp="${file}.tmp.$$"
trap 'rm -f "$raw" "$tmp"' EXIT
sed 's/^[^:]*: /_BSD_HEADERS=/' "$raw" > "$tmp" || exit $?
mv -f "$tmp" "$file"
