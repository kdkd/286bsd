#!/bin/sh

usage()
{
    echo 'usage: mkdep [-ap] [-f FILE] [cc_flags] source ...' >&2
    exit 2
}

output=.depend
append=0
program=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        -a) append=1 ;;
        -p) program=1 ;;
        -f)
            [ "$#" -ge 2 ] && [ -n "$2" ] || usage
            shift
            output=$1
            ;;
        *) break ;;
    esac
    shift
done
[ "$#" -gt 0 ] || usage

flags=
# Keep source names as positional arguments and compiler switches as
# plain words for the native cc command parser.
remaining=$#
while [ "$remaining" -gt 0 ]; do
    word=$1
    shift
    remaining=$((remaining - 1))
    case "$word" in
        -I|-D|-U)
            [ "$remaining" -gt 0 ] || usage
            word=$word$1
            shift
            remaining=$((remaining - 1))
            ;;
        -I*|-D*|-U*) ;;
        -*) usage ;;
        *)
            set -- "$@" "$word"
            continue
            ;;
    esac
    case "$word" in
        *[!A-Za-z0-9_./=+-]*)
            echo "mkdep: unsupported compiler option $word" >&2
            exit 2
            ;;
    esac
    flags="$flags $word"
done
[ "$#" -gt 0 ] || usage

case "$output" in
    -*) output=./$output; directory=. ;;
    */*) directory=${output%/*} ;;
    *) directory=. ;;
esac
[ -n "$directory" ] || directory=/
stage=$(mktemp "$directory/.mkdep.XXXXXX") || exit 1
trap 'rm -f "$stage"' EXIT
set -o pipefail
if [ "$append" -eq 1 ] && [ -e "$output" ]; then
    cat "$output" > "$stage" || exit 1
fi

for source in "$@"; do
    if [ "$program" -eq 1 ]; then
        cc -M $flags "$source" | sed 's/\.o:/:/' >> "$stage" || exit 1
    else
        cc -M $flags "$source" >> "$stage" || exit 1
    fi
done
mv -f "$stage" "$output"
