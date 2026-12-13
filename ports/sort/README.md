# GNU sort on 286BSD

The FreeBSD 2.2.8 GNU `sort` port sorts files and pipelines that exceed
the shell's in-memory workspace. It writes sorted runs to CF and merges
them in pairs as it reads, so a file with many short lines needs fewer
temporary directory slots. Use a split-shell CF image with at least
4 MiB of RAM.
The build uses GCC IA-16, NASM, and Node.

```sh
make ia16-sort
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/sort.img
node tools/cfspool.mjs put build/sort.img gsort build/ia16-sort/sort
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=4M DISK=build/sort.img
```

At the 286BSD prompt, sort by a numeric key or merge two sorted files.

```sh
/usr/gsort -n -k 2,2 /usr/scores
/usr/gsort -mu /usr/left /usr/right > /usr/combined
/usr/gsort -o /usr/scores /usr/scores
```

Temporary runs use `/usr` by default. Use `-T DIRECTORY` or `TMPDIR` to
choose another writable directory. Each input line can hold up to 4,095
bytes before its newline. Each CF run and output file can hold up to
65,535 bytes. Allow free slots for the temporary runs as well as the
output. The program removes its runs after completion and handled I/O
errors. Resetting the machine or killing the process can leave a run
file with a name beginning with `sort` and ending in six letters or
digits.

`-o` stages output in the destination directory and replaces the
destination after a successful sort. A write or input error leaves an
existing destination intact. Use `-n` for exact decimal ordering. The
original floating-point `-g` option is unavailable in this port.

The original source, manual, and GNU GPL are under
`vendor/freebsd-2.2.8/gnu/usr.bin/sort`. `make test-ia16-sort` tests sorting
and merging on CF in QEMU.
[FreeBSD 2.2.8 source](https://github.com/freebsd/freebsd-src/tree/8eb115465a9db8d2a05eaf5244d6e5e8a54087c2/gnu/usr.bin/sort)

On the first physical test, an IBM AT with a 6 MHz 80286 and XTIDE CF
sorted 2,000 five-digit numbers in 5.23 seconds. The 12,000-byte result
matched the host checksum, passed `gsort -cu`, and produced zero ATA
transfer errors. The same test also passed on the DOSBox-X 80286 CPU model.

The pairwise merge build reduced a 35,000-line file of blank lines to
one line with `gsort -u` in 33.01 seconds on the same IBM AT. The
result matched the host checksum and the run produced zero ATA transfer
errors.
