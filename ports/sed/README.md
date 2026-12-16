# BSD sed on 286BSD

The FreeBSD 2.2.8 stream editor runs as `bsdsed` on a split CompactFlash
system with extended RAM. Use it for regular expression substitutions,
line ranges, branches, translations, pattern and hold spaces, and
scripts loaded with `-f`. Script files can use Unix or DOS line endings.

Build with GCC IA-16 and an ELF-capable archiver. The target builds the
[BSD regex library](../regex/README.md) as a dependency.

```sh
make test-ia16-sed
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/sed.img
node tools/cfspool.mjs put build/sed.img bsdsed build/ia16-sed/bsdsed
make run-cf CF_NET=1 CF_RAM=4M DISK=build/sed.img
```

In the guest, run the editor from the CompactFlash volume.

```sh
echo at286 | /usr/bsdsed 's/[0-9][0-9]*/[&]/'
```

The output is `at[286]`. Pattern space, hold space, and compiled scripts
share the worker heap. Script lines fit within 2,048 bytes.
`make cf-ash-split` and `make cf-ash-toolchain` include a `sed` build that
uses a separate code segment, leaving more data space for compiled regular
expressions. `make test-ia16-sed-split` checks that build in QEMU.
[GCC IA-16 toolchain setup](../../docs/ia16.md)

The imported sources and manual retain their original license. This
product includes software developed by the University of California,
Berkeley and its contributors.
