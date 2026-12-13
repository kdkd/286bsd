#!/bin/sh

if [ $# -ne 1 ]; then
    echo 'usage: pico file' >&2
    exit 1
fi
edit -p "$1"
