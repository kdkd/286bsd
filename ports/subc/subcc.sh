#!/bin/sh

usage()
{
    echo 'usage: subcc [-o program] [-D name[=value]] [-I dir] file ...' >&2
    echo '       subcc -c [-o object.o] [-D name[=value]] [-I dir] source.c' >&2
    echo '       subcc -E [-o output] [-D name[=value]] [-I dir] source.c' >&2
    exit 2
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
files=0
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
        -D*|-I*) set -- "$@" "$arg" || exit 1 ;;
        -*)
            echo "subcc: unsupported option $arg" >&2
            exit 2
            ;;
        *.c|*.o)
            files=$((files + 1))
            # Keep paths outside the positional compiler flags. Expand the
            # quoted path only when eval executes the numbered assignment.
            eval "file_$files=\"\$arg\"" || exit 1
            ;;
        *) usage ;;
    esac
done
[ "$files" -gt 0 ] || usage
if [ "$mode" != link ]; then
    [ "$files" -eq 1 ] || usage
    case "$file_1" in *.c) ;; *) usage ;; esac
fi

index=1
while [ "$index" -le "$files" ]; do
    eval "input=\"\$file_$index\"" || exit 1
    if [ "$input" = "$output" ]; then
        echo "subcc: output path is also an input file" >&2
        exit 2
    fi
    index=$((index + 1))
done

if [ "$mode" != link ]; then
    source=$file_1
    if [ "$mode" = -c ]; then
        leaf=${source##*/}
        output=${output:-${leaf%.c}.o}
    elif [ -z "$output" ]; then
        subc "$@" -E "$source"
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
        echo "$object_format" > "$staged" || exit 1
        subc "$@" -c 999 "$source" >> "$staged" || exit 1
    else
        subc "$@" -E "$source" > "$staged" || exit 1
    fi
    mv -f "$staged" "$output"
    exit "$?"
fi

link=$work/link.s
echo '%include "/usr/src/ports/subc/subc-286.inc"' > "$link" || exit 1
module=1
while [ "$module" -le "$files" ]; do
    eval "source=\"\$file_$module\"" || exit 1
    case "$source" in
        *.c) subc "$@" -c "$module" "$source" > "$work/module$module.s" || exit 1 ;;
        *.o) link_object "$source" > "$work/module$module.s" || exit 1 ;;
    esac
    echo "%include \"$work/module$module.s\"" >> "$link" || exit 1
    module=$((module + 1))
done
echo 'subc_program_end:' >> "$link" || exit 1
as -O -b -o "${output:-a.out}" "$link"
