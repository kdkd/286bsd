#!/bin/sh
set -e

cd "$(dirname "$0")"
autoconf=${AUTOCONF:-autoconf}
if [ "$("$autoconf" --version)" != 'Autoconf version 2.13' ]; then
    echo 'Set AUTOCONF to the GNU Autoconf 2.13 executable.' >&2
    exit 1
fi
raw=$(mktemp configure.XXXXXX)
trap 'rm -f "$raw"' EXIT
"$autoconf" configure.in > "$raw"
chmod +x "$raw"
mv "$raw" configure
