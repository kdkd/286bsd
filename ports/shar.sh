#!/bin/sh

if [ $# -eq 0 ]; then
    echo 'usage: shar file ...' >&2
    exit 64
fi

for path
do
    case "$path" in
        ''|/*|-*|..|../*|*/..|*/../*|*[!A-Za-z0-9_./+-]*)
            echo "shar: invalid relative path $path" >&2
            exit 66
            ;;
    esac
    if [ ! -d "$path" ] && [ ! -r "$path" ]; then
        echo "shar: cannot read $path" >&2
        exit 66
    fi
done

echo '# This is a shell archive.'
echo '# Run sh on this file in the directory where you want to extract it.'

for path
do
    if [ -d "$path" ]; then
        echo "echo c - $path"
        echo "mkdir -p $path > /dev/null 2>&1 || exit 1"
    else
        echo "echo x - $path"
        echo "sed 's/^X//' > $path << 'END-of-file'"
        sed 's/^/X/' "$path" || exit 1
        echo END-of-file
        echo '[ $? -eq 0 ] || exit 1'
    fi
done

echo 'exit 0'
