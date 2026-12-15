#!/bin/sh

usage()
{
    echo 'usage: subcc [-o program] [-D name[=value]] [-I dir] file ...' >&2
    echo '       subcc -c [-o object.o] [-D name[=value]] [-I dir] source.c' >&2
    echo '       subcc -E [-o output] [-D name[=value]] [-I dir] source.c' >&2
    exit 2
}

run_subc()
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
    if [ "$mode" = -E ]; then
        subc "$@" -E "$input"
    else
        subc "$@" -c "$module" "$input"
    fi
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
mode=link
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
        -c|-E)
            if [ "$mode" != link ] && [ "$mode" != "$arg" ]; then usage; fi
            mode=$arg
            ;;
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
if [ "$mode" != link ]; then
    [ "$sources" -eq 1 ] && [ "$objects" -eq 0 ] || usage
fi

for input in "$@"; do
    if [ "$input" = "$output" ]; then
        echo "subcc: output path is also an input file" >&2
        exit 2
    fi
done

if [ "$mode" != link ]; then
    for source in "$@"; do
        case "$source" in -D*|-I*) continue ;; esac
        break
    done
    if [ "$mode" = -c ]; then
        leaf=${source##*/}
        output=${output:-${leaf%.c}.o}
    elif [ -z "$output" ]; then
        run_subc "$source" "$@"
        exit "$?"
    fi
    if [ -d "$output" ]; then
        echo "subcc: output path is a directory" >&2
        exit 2
    fi
fi

work=/usr/tmp/.subcc.$$
mkdir -p /usr/tmp || exit 1
mkdir "$work" || exit 1
trap 'rm -rf "$work"' EXIT
object_format='; 286BSD SubC object 1'

if [ "$mode" != link ]; then
    staged=$work/module.out
    if [ "$mode" = -c ]; then
        module=999
        echo "$object_format" > "$staged" || exit 1
    fi
    run_subc "$source" "$@" >> "$staged" || exit 1
    mv -f "$staged" "$output"
    exit "$?"
fi

link=$work/link.s
echo '%include "/usr/src/ports/subc/subc-286.inc"' > "$link" || exit 1
module=1
for source in "$@"; do
    case "$source" in
        -D*|-I*) continue ;;
        *.c) run_subc "$source" "$@" > "$work/module$module.s" || exit 1 ;;
        *.o) link_object "$source" > "$work/module$module.s" || exit 1 ;;
    esac
    echo "%include \"$work/module$module.s\"" >> "$link" || exit 1
    module=$((module + 1))
done
echo 'subc_program_end:' >> "$link" || exit 1
as -O -b -o "${output:-a.out}" "$link"
