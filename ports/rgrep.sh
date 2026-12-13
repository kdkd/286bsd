#!/bin/sh

if [ $# -lt 1 ] || [ $# -gt 2 ]; then
    echo 'usage: rgrep PATTERN [PATH]' >&2
    exit 2
fi

pattern=$1
root=.
if [ $# -eq 2 ]; then root=$2; fi
grep -q -e "$pattern" /dev/null
if [ "$?" -eq 2 ]; then exit 2; fi

work=$(mktemp -d /usr/.rgrep.XXXXXX) || exit 2
trap 'rm -rf "$work"' EXIT
paths=$work/paths
if ! find "$root" -type f -print0 > "$paths"; then
    echo "rgrep: cannot list $root" >&2
    exit 2
fi

status=1
IFS=
exec 3< "$paths" || exit 2
while read -u 3 -r -d "" file; do
    if [ "$file" = "$paths" ]; then continue; fi
    grep -Hn -e "$pattern" "$file"
    result=$?
    if test "$result" -eq 2; then
        status=2
    elif test "$result" -eq 0 && test "$status" -ne 2; then
        status=0
    fi
done
exec 3<&-
exit "$status"
