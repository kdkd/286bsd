#!/bin/sh

usage()
{
    echo 'usage: subcc [-o program] [-D name[=value]] [-U name] [-I dir] file ...' >&2
    echo '       subcc -msplit [-o program] [-D name[=value]] [-U name] [-I dir] file ...' >&2
    echo '       subcc -c [-msplit] [-o object.o] [-D name[=value]] [-U name] [-I dir] source.c' >&2
    echo '       subcc -E [-o output] [-D name[=value]] [-U name] [-I dir] source.c' >&2
    exit 2
}

link_object()
{
    if ! read -r signature < "$1"; then
        echo "subcc: $1 is not a SubC object" >&2
        return 1
    fi
    if [ "$signature" != "$object_format" ]; then
        case "$signature" in
            "$combined_format"|"$split_format")
                echo "subcc: $1 uses a different segment model" >&2 ;;
            *) echo "subcc: $1 is not a SubC object" >&2 ;;
        esac
        return 1
    fi
    # Change the module prefix on private labels and keep external names.
    sed -e "s/^M999\([_L]\)/M$module\1/" \
        -e "s/\([^A-Za-z0-9_]\)M999\([_L]\)/\1M$module\2/g" "$1"
}

output=
mode=link
split=0
files=0
remaining=$#
while [ "$remaining" -gt 0 ]; do
    arg=$1
    shift
    remaining=$((remaining - 1))
    case "$arg" in
        -o|-D|-U|-I)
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
        -msplit) split=1 ;;
        -o*) output=${arg#-o} ;;
        -D*|-U*|-I*) set -- "$@" "$arg" || exit 1 ;;
        -*)
            echo "subcc: unsupported option $arg" >&2
            exit 2
            ;;
        *.c|*.o)
            files=$((files + 1))
            if [ "$files" -eq 1 ]; then
                file_1=$arg
            else
                # Expand the path inside the quoted numbered assignment.
                eval "file_$files=\"\$arg\"" || exit 1
            fi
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
    if [ "$index" -eq 1 ]; then
        input=$file_1
    else
        eval "input=\"\$file_$index\"" || exit 1
    fi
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
combined_format='; 286BSD SubC object 1'
split_format='; 286BSD SubC object 2'
object_format=$combined_format
if [ "$split" -eq 1 ]; then
    object_format=$split_format
fi

if [ "$mode" != link ]; then
    staged=$work/module.out
    if [ "$mode" = -c ]; then
        echo "$object_format" > "$staged" || exit 1
        if [ "$split" -eq 1 ]; then
            echo '%ifndef SUBC_LINK_DATA' >> "$staged" || exit 1
            subc "$@" -s 999 "$source" "$work/data.s" >> "$staged" || exit 1
            echo '%else' >> "$staged" || exit 1
            cat "$work/data.s" >> "$staged" || exit 1
            echo '%endif' >> "$staged" || exit 1
        else
            subc "$@" -c 999 "$source" >> "$staged" || exit 1
        fi
    else
        subc "$@" -E "$source" > "$staged" || exit 1
    fi
    mv -f "$staged" "$output"
    exit "$?"
fi

link=$work/link.s
runtime=subc-286.inc
data=$work/data.s
if [ "$split" -eq 1 ]; then
    runtime=subc-split.inc
    : > "$data" || exit 1
fi
echo "%include \"/usr/src/ports/subc/$runtime\"" > "$link" || exit 1
module=1
while [ "$module" -le "$files" ]; do
    if [ "$module" -eq 1 ]; then
        source=$file_1
    else
        eval "source=\"\$file_$module\"" || exit 1
    fi
    text_asm=$work/module$module.s
    data_asm=$text_asm
    case "$source" in
        *.c)
            if [ "$split" -eq 1 ]; then
                data_asm=$work/data$module.s
                subc "$@" -s "$module" "$source" "$data_asm" > "$text_asm" || exit 1
            else
                subc "$@" -c "$module" "$source" > "$text_asm" || exit 1
            fi
            ;;
        *.o) link_object "$source" > "$text_asm" || exit 1 ;;
    esac
    if [ "$split" -eq 1 ]; then
        echo "%include \"$data_asm\"" >> "$data" || exit 1
    fi
    echo "%include \"$text_asm\"" >> "$link" || exit 1
    module=$((module + 1))
done
echo 'subc_program_end:' >> "$link" || exit 1
if [ "$split" -eq 1 ]; then
    # Include each data module once for its file bytes and again for BSS.
    echo '%define SUBC_LINK_DATA 1' >> "$link" || exit 1
    echo 'subc_data_start:' >> "$link" || exit 1
    echo "%include \"$data\"" >> "$link" || exit 1
    echo 'subc_initialized_end:' >> "$link" || exit 1
    echo 'absolute SUBC_DATA_BASE + subc_initialized_end - subc_data_start' >> "$link" || exit 1
    echo '%define SUBC_ONLY_BSS 1' >> "$link" || exit 1
    echo "%include \"$data\"" >> "$link" || exit 1
    echo 'subc_data_end:' >> "$link" || exit 1
    # These reservations check the data field width and code address limit.
    echo 'resb 32767 - (subc_data_end - SUBC_DATA_BASE)' >> "$link" || exit 1
    echo 'absolute subc_program_end - subc_entry' >> "$link" || exit 1
    echo 'resb SUBC_DATA_BASE' >> "$link" || exit 1
fi
as -O -b -o "${output:-a.out}" "$link"
