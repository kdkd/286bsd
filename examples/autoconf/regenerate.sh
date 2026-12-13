#!/bin/sh
set -e

cd "$(dirname "$0")"
raw=$(mktemp configure.XXXXXX)
trap 'rm -f "$raw" "$raw.adapted"' EXIT
"${AUTOCONF:-autoconf}" configure.in > "$raw"

# Use a subshell group to collect output from each helper's sh invocation.
sed -e 's@`\(${CONFIG_SHELL-/bin/sh} \$ac_config_guess\)`@`(\1)`@' \
    -e 's@`\(${CONFIG_SHELL-/bin/sh} \$ac_config_sub \$host_alias\)`@`(\1)`@' \
    "$raw" > "$raw.adapted"
grep -qF '`(${CONFIG_SHELL-/bin/sh} $ac_config_guess)`' "$raw.adapted"
grep -qF '`(${CONFIG_SHELL-/bin/sh} $ac_config_sub $host_alias)`' "$raw.adapted"
chmod +x "$raw.adapted"
mv "$raw.adapted" configure
