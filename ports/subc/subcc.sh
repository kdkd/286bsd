#!/bin/sh

usage()
{
    echo 'usage: subcc [-o program] [-D name[=value]] [-I dir] source.c ...' >&2
    exit 2
}

compile_source()
{
    input=$1
    shift
    remaining=$#
    while [ "$remaining" -gt 0 ]; do
        case "$1" in
            -D*|-I*) set -- "$@" "$1" ;;
        esac
        shift
        remaining=$((remaining - 1))
    done
    subc "$@" -c "$module" "$input" > "$work/module$module.s"
}

output=a.out
sources=0
remaining=$#
while [ "$remaining" -gt 0 ]; do
    arg=$1
    shift
    remaining=$((remaining - 1))
    case "$arg" in
        -o|-D|-I)
            [ "$remaining" -gt 0 ] && [ -n "$1" ] || usage
            arg=$arg$1
            shift
            remaining=$((remaining - 1))
            ;;
    esac
    case "$arg" in
        -o*) output=${arg#-o} ;;
        -D*|-I*) set -- "$@" "$arg" ;;
        -*) usage ;;
        *.c)
            sources=$((sources + 1))
            set -- "$@" "$arg"
            ;;
        *) usage ;;
    esac
done
[ "$sources" -gt 0 ] || usage

work=/usr/tmp/.subcc.$$
mkdir -p /usr/tmp || exit 1
mkdir "$work" || exit 1
trap 'rm -rf "$work"' EXIT
link=$work/link.s
echo '%include "/usr/src/ports/subc/subc-286.inc"' > "$link" || exit 1
module=1
for source in "$@"; do
    case "$source" in
        -D*|-I*) continue ;;
    esac
    if [ "$source" = "$output" ]; then
        echo "subcc: output path is also a source file" >&2
        exit 2
    fi
    compile_source "$source" "$@" || exit 1
    echo "%include \"$work/module$module.s\"" >> "$link" || exit 1
    module=$((module + 1))
done
echo 'subc_program_end:' >> "$link" || exit 1
as -O -b -o "$output" "$link"
