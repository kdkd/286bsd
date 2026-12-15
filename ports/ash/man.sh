#!/bin/sh

where=no
case "$1" in
    -w) where=yes; shift ;;
esac

case $# in
    1) sections='1 2 3 4 5 6 7 8 9' ;;
    2) sections=$1; shift
       case "$sections" in [1-9]) ;; *) sections= ;; esac ;;
    *) sections= ;;
esac

case "$1" in ''|*/*) sections= ;; esac
if test -z "$sections"; then
    echo 'usage: man [-w] [section] name' >&2
    exit 2
fi

for section in $sections; do
    for directory in /usr/share/man /usr/man; do
        page=$directory/man$section/$1.$section
        if test -f "$page"; then
            if test "$where" = yes; then
                echo "$page"
                exit 0
            fi
            exec cat "$page"
        fi
    done
done

echo "man: no entry for $1" >&2
exit 1
