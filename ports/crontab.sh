#!/bin/sh

table=/root/crontab

if [ "$#" != 1 ]; then
    echo 'usage: crontab file | - | -e | -l | -r' >&2
    exit 2
fi
if [ "$(id -u)" != 0 ]; then
    echo 'crontab: use the root console' >&2
    exit 1
fi

case "$1" in
    -l)
        if [ ! -f "$table" ]; then
            echo 'crontab: no crontab for root' >&2
            exit 1
        fi
        cat "$table"
        exit $?
        ;;
    -r)
        rm -f "$table" && sync
        exit $?
        ;;
    -e|-)
        ;;
    -*)
        echo 'usage: crontab file | - | -e | -l | -r' >&2
        exit 2
        ;;
esac

if [ -d "$table" ]; then
    echo 'crontab: /root/crontab is a directory' >&2
    exit 1
fi
temp=$(mktemp /root/.cr.XXXXXX) || exit 1
trap 'rm -f "$temp"' EXIT
case "$1" in
    -e)
        if [ -f "$table" ]; then
            cp "$table" "$temp" || exit 1
        fi
        editor=$VISUAL
        [ -n "$editor" ] || editor=$EDITOR
        "${editor:-vi}" "$temp" || exit 1
        if cmp -s "$temp" "$table"; then
            exit 0
        fi
        ;;
    -)
        cat > "$temp" || exit 1
        ;;
    *)
        cp "$1" "$temp" || exit 1
        ;;
esac

if ! cron -c "$temp"; then
    if [ "$1" = -e ]; then
        trap - EXIT
        echo "crontab: edit saved in $temp" >&2
    fi
    exit 1
fi
mv "$temp" "$table" && sync
