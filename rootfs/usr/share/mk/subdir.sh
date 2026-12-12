#!/bin/sh
target=$1
destdir=$2
for dir in $3; do
    echo "===> $dir"
    make -C "$dir" DESTDIR="$destdir" $target || exit $?
done
