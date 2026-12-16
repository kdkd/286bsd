#!/bin/sh

if [ $# -ne 0 ]; then
    echo 'usage: locate.updatedb' >&2
    exit 2
fi

set -e
work=$(mktemp -d /usr/.locate.XXXXXX)
trap 'rm -rf "$work"' EXIT
find /bin /dev /etc /lib /sbin /usr /var > "$work/paths"
locate.code -x "$work" < "$work/paths" > "$work/database"
locate -d "$work/database" -c / > /dev/null
mv -f "$work/database" /usr/locate.database
