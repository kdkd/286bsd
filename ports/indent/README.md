# FreeBSD indent on 286BSD

`indent` formats C source using the FreeBSD 2.2.8 implementation. It
supports classic BSD indentation options and `.indent.pro` files. Use
a split CF system with at least 4 MiB of RAM.

Build with GCC IA-16. On macOS, the DOSBox-X wrapper can build the same
target. [GCC IA-16 instructions](../../docs/ia16.md)

```sh
make test-ia16-indent
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/indent.img
node tools/cfspool.mjs put build/indent.img indent build/ia16-indent/indent
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=4M DISK=build/indent.img
```

In the guest, format a program without replacing its original file.

```sh
/usr/indent -npro -i4 hello.c formatted.c
```

`-st` reads standard input and writes standard output. If you pass one
filename, `indent` saves its old contents as `NAME.BAK` in the current
directory and replaces the input after formatting succeeds. Move the
backup before formatting the same file again. Files saved through an
explicit output name also replace their destination after formatting
succeeds.

The imported source and manual retain the original license. This
product includes software developed by the University of California,
Berkeley and its contributors.
[FreeBSD 2.2.8 indent sources](https://cgit.freebsd.org/src/tree/usr.bin/indent?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
