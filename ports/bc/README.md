# GNU bc on 286BSD

This port builds GNU `bc` 1.03 from FreeBSD 2.2.8. Use the split-shell
CF server with at least 4 MiB of RAM. The interpreter supports functions,
arrays, control flow, and the standard `-l` math library. It uses integer
arithmetic and runs without an 80287.

Build it on a host with GCC IA-16, GNU Bison, NASM, and Node.

```sh
make ia16-bc
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/bc.img
node tools/cfspool.mjs put build/bc.img bc build/ia16-bc/bc
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=4M DISK=build/bc.img
```

At the 286BSD prompt, evaluate an integer power, a decimal square root,
or the sine of one radian.

```sh
echo '2^200' | /spool/bc
echo 'scale=20; sqrt(2)' | /spool/bc
echo 's(1)' | /spool/bc -l
```

The port limits intermediate values to 4,096 digits and `scale` to
1,024 decimal places. The program and calculation share the worker's
memory, so the available heap can limit a calculation sooner. Type
`limits` for interpreter limits.

Original source and license files are in
`vendor/freebsd-2.2.8/gnu/usr.bin/bc`. The compact scanner is in this
directory. The `prepare` target stages the sources, runs Bison, and
generates the GCC IA-16 layout for a DOS toolchain build.
[GCC IA-16 DOS toolchain instructions](../../docs/ia16.md#use-the-dos-toolchain-from-macos)
