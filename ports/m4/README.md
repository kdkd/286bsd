# FreeBSD m4 on 286BSD

`bsdm4` is the FreeBSD 2.2.8 macro processor by Ozan Yigit. It supports
nested macro expansion, file inclusion, signed 16-bit arithmetic, and
output diversions backed by temporary files on CF. The compact native
`m4` remains available in the base system. Use a split CF image with at
least 4 MiB of RAM and a writable `/usr/tmp`.

Build and test with GCC IA-16. On macOS, the DOSBox-X wrapper can build
the same target. [GCC IA-16 instructions](../../docs/ia16.md)

```sh
make test-ia16-m4
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/m4.img
node tools/cfspool.mjs put build/m4.img bsdm4 build/ia16-m4/bsdm4
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=4M DISK=build/m4.img
```

In the guest, run `/usr/bsdm4 input.m4` or pipe text into `/usr/bsdm4`.
The following input prints `Welcome to 286BSD` and then `48`.

```m4
define(`system_name', `286BSD')dnl
Welcome to system_name
eval(6 * (7 + 1))
```

`maketemp` creates an empty file. Remove it after use. On a
`make cf-ash` image, `syscmd` runs a shell command and `sysval` expands
to its encoded wait status. On a standard image, `sysval` reports the
wait status for a shell launch failure, `32512`.

The imported source and manual retain the original license. This
product includes software developed by the University of California,
Berkeley and its contributors.
[FreeBSD 2.2.8 m4 sources](https://cgit.freebsd.org/src/tree/usr.bin/m4?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
