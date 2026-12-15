#!/bin/sh
makecmd=$1
target=$2
destdir=${3#DESTDIR=}
for dir in $4; do
    echo "===> $dir"
    "$makecmd" -C "$dir" DESTDIR="$destdir" "$target" || exit $?
done
