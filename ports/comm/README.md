# FreeBSD comm on 286BSD

FreeBSD 2.2.8's `comm` compares two sorted files and prints lines
unique to each input and lines common to both. This build accepts
lines of up to 2,048 bytes including the newline. Use `-i` to ignore
case and name either input `-` to read it from standard input.

Build the original source with GCC IA-16. The executable needs
a split CF image and extended RAM. Its two line buffers live on
a 6 KiB stack. Use 8 MiB in QEMU.

```sh
make ia16-comm
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/comm.img
node tools/cfspool.mjs put build/comm.img bsdcomm build/ia16-comm/comm
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=8M DISK=build/comm.img
```

Run `/usr/bsdcomm -12 LEFT RIGHT` to print lines common to both
files. The base system also includes `comm` for machines with
conventional memory.
[GCC IA-16 instructions](../../docs/ia16.md)
[FreeBSD 2.2.8 source](https://cgit.freebsd.org/src/tree/usr.bin/comm?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
