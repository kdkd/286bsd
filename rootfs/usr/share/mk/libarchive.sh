#!/bin/sh
set -f
target="$1"
ar="$2"
deps="$3"
compile="$4"
set -- $5
test "$#" -gt 0 || exit 1

matching_dependencies()
{
    test "$deps" != - && test -f "$deps" || return 1
    read -r tag saved_compile < "$deps" || return 1
    test "$tag" = '#cc' && test "$saved_compile" = "$compile"
}

can_update()
{
    test "$target" -nt "$deps" && test -f "$stamp" || return 1
    matching_dependencies || return 1
    cp -p "$target" "$tmp" && test "$tmp" -nt "$deps" || return 1
    fingerprint=$(cksum "$tmp") || return 1
    previous=$(cat "$stamp") || return 1
    test "$previous" = "${fingerprint% *} $compile : $all_sources"
}

current_source()
{
    test "$tmp" -nt "$1" || return 1
    record=$(grep -F "#deps $1 :" "$deps") || return 1
    set -- $record
    shift 3
    for header in "$@"; do
        test "$tmp" -nt "$header" || return 1
    done
    return 0
}

tmp="${target}.new.$$"
stamp="${target}.flags"
trap 'rm -f "$tmp"' EXIT
objects=
sources=
for source in "$@"; do
    sources="${sources:+$sources }$source"
    name=${source##*/}
    objects="${objects:+$objects }${name%.c}.o"
done
all_sources=$sources

# Reuse members from the archive that was published, with its timestamp.
# Local .o files may have been written by a different or unfinished build.
changed=
if can_update; then
    for source in "$@"; do
        if ! current_source "$source"; then
            changed="${changed:+$changed }$source"
        fi
    done
fi

if [ -n "$changed" ]; then
    sources=$changed
    objects=
    for source in $changed; do
        name=${source##*/}
        objects="${objects:+$objects }${name%.c}.o"
    done
else
    rm -f "$tmp" || exit $?
fi
/usr/bin/ash -c "$compile $sources" || exit $?
"$ar" rc "$tmp" $objects || exit $?
# Bind the compiler flags to the published bytes, even after a failed build
# or if another recipe replaces the archive.
fingerprint=
if matching_dependencies; then
    fingerprint=$(cksum "$tmp") || fingerprint=
fi
mv -f "$tmp" "$target" || exit $?
if [ -n "$fingerprint" ]; then
    echo "${fingerprint% *} $compile : $all_sources" > "$stamp" || :
fi
