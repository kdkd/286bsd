#!/bin/sh

usage()
{
    echo 'usage: subcc [-o program] [-D name[=value]] [-I dir] file ...' >&2
    echo '       subcc -c [-o object.o] [-D name[=value]] [-I dir] source.c' >&2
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
    subc "$@" -c "$module" "$input"
}

link_object()
{
    if ! read -r signature < "$1" || [ "$signature" != "$object_format" ]; then
        echo "subcc: $1 is not a SubC object" >&2
        return 1
    fi
    # Change the module prefix on private labels and keep external names.
    sed -e "s/^M999\([_L]\)/M$module\1/" \
        -e "s/\([^A-Za-z0-9_]\)M999\([_L]\)/\1M$module\2/g" "$1"
}

output=
compile_only=0
sources=0
objects=0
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
        -c) compile_only=1 ;;
        -o*) output=${arg#-o} ;;
        -D*|-I*) set -- "$@" "$arg" ;;
        -*)
            echo "subcc: unsupported option $arg" >&2
            exit 2
            ;;
        *.c)
            sources=$((sources + 1))
            set -- "$@" "$arg"
            ;;
        *.o)
            objects=$((objects + 1))
            set -- "$@" "$arg"
            ;;
        *) usage ;;
    esac
done
[ "$((sources + objects))" -gt 0 ] || usage
if [ "$compile_only" -eq 1 ]; then
    [ "$sources" -eq 1 ] && [ "$objects" -eq 0 ] || usage
fi

for input in "$@"; do
    if [ "$input" = "$output" ]; then
        echo "subcc: output path is also an input file" >&2
        exit 2
    fi
done

work=/usr/tmp/.subcc.$$
mkdir -p /usr/tmp || exit 1
mkdir "$work" || exit 1
trap 'rm -rf "$work"' EXIT
object_format='; 286BSD SubC object 1'

if [ "$compile_only" -eq 1 ]; then
    for source in "$@"; do
        case "$source" in -D*|-I*) continue ;; esac
        leaf=${source##*/}
        output=${output:-${leaf%.c}.o}
        if [ -d "$output" ]; then
            echo "subcc: output path is a directory" >&2
            exit 2
        fi
        module=999
        echo "$object_format" > "$work/module.o" || exit 1
        compile_source "$source" "$@" >> "$work/module.o" || exit 1
        mv -f "$work/module.o" "$output"
        exit "$?"
    done
fi

link=$work/link.s
echo '%include "/usr/src/ports/subc/subc-286.inc"' > "$link" || exit 1
module=1
for source in "$@"; do
    case "$source" in
        -D*|-I*) continue ;;
        *.c) compile_source "$source" "$@" > "$work/module$module.s" || exit 1 ;;
        *.o) link_object "$source" > "$work/module$module.s" || exit 1 ;;
    esac
    echo "%include \"$work/module$module.s\"" >> "$link" || exit 1
    module=$((module + 1))
done
echo 'subc_program_end:' >> "$link" || exit 1
as -O -b -o "${output:-a.out}" "$link"
