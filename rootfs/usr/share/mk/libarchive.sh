#!/bin/sh
target="$1"
ar="$2"
shift 2
tmp="${target}.new.$$"
trap 'rm -f "$tmp"' EXIT
"$ar" rc "$tmp" "$@" || exit $?
mv -f "$tmp" "$target"
