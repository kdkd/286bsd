# GNU dc on 286BSD

This port builds the `dc` calculator from FreeBSD 2.2.8 with GCC IA-16.
It uses integer arithmetic for decimal numbers, so it runs without an
80287. Use the split-shell CF server with at least 4 MiB of RAM.

Build it on a host with `ia16-elf-gcc`, `ia16-elf-ld`, NASM, and Node.

```sh
make ia16-dc
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/dc.img
node tools/cfspool.mjs put build/dc.img dc build/ia16-dc/dc
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=4M DISK=build/dc.img
```

At the 286BSD prompt, raise two to the 200th power or compute a square
root to 20 decimal places.

```sh
echo '2 200 ^ p' | /spool/dc
echo '20 k 2 v p' | /spool/dc
```

The port limits each number to 4,096 digits, the scale setting to 1,024
decimal places, and macro execution to 16 nested calls. The available
worker heap also limits the calculation. On a `make cf-ash` image,
type `!echo hello` at the `dc` prompt to run a shell command. The
calculator resumes reading commands after the shell exits.

The original code and licenses are in `vendor/freebsd-2.2.8/gnu/usr.bin`.
The port stays in the host checkout so the CF releases retain room for
the native rebuild sources.
The build applies the shared number library patch and `286bsd.patch`
to a copy of the two source directories.
The `prepare` target in this directory's Makefile stages the same sources
and generates the GCC IA-16 layout for a DOS toolchain build.
[GCC IA-16 DOS toolchain instructions](../../docs/ia16.md#use-the-dos-toolchain-from-macos)
