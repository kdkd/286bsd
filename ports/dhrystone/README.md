# Dhrystone 2.1

This port uses Reinhold P. Weicker's C benchmark as adapted in Linux
6.12. The userspace port changes allocation, timing, and result reporting
outside the measured loop. [Linux 6.12 source](https://github.com/torvalds/linux/blob/v6.12/lib/dhry_1.c)
[FreeBSD port](https://cgit.freebsd.org/ports/tree/benchmarks/dhrystone/)

The command checks the final values from the benchmark and prints a rate
when the measured loop lasts at least two seconds. Record the compiler,
flags, and machine when comparing results. The IA-16 build uses 16-bit
integers and accepts up to 32,000 iterations in one run.

## Modern Unix host

Run from the repository root.

```sh
mkdir -p build
cc -std=c99 -D_POSIX_C_SOURCE=200809L -Os -fno-inline -fno-builtin \
  -o build/dhrystone-host ports/dhrystone/main.c \
  ports/dhrystone/dhry_1.c ports/dhrystone/dhry_2.c
build/dhrystone-host 250000000
```

## 286BSD

Install GCC IA-16 and matching binutils. Use a split CF build and at least
4 MiB of RAM for the benchmark's arrays and executable. The generated
startup object uses the kernel's 100 Hz monotonic clock.

```sh
sh -eu <<'SH'
dir=build/ia16-dhry
make build/shell-cf-split.bin
node tools/ia16.mjs layout build/shell-cf-split.bin "$dir" --large-text --heap-bss
nasm -I "$dir/" -f elf32 -o "$dir/crt.o" "$dir/crt.asm"
set -- -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode -Os \
  -ffreestanding -fno-inline -fno-builtin -ffunction-sections -fdata-sections
for source in main dhry_1 dhry_2; do
  ia16-elf-gcc "$@" -I rootfs/usr/include -c "ports/dhrystone/$source.c" -o "$dir/$source.o"
done
libgcc=$(ia16-elf-gcc "$@" -print-libgcc-file-name)
ia16-elf-ld --gc-sections -T "$dir/286bsd.ld" -o "$dir/dhrystone.elf" \
  "$dir/crt.o" "$dir/main.o" "$dir/dhry_1.o" "$dir/dhry_2.o" "$libgcc"
node tools/ia16.mjs pack build/shell-cf-split.bin "$dir/dhrystone.elf" "$dir/DHRY"
SH
```

Copy `build/ia16-dhry/DHRY` to the DOS CF card and run `/mnt/dos/DHRY` in
286BSD. To try it in QEMU, build a separate CF image and install the
binary in its spool.

```sh
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/cf-dhrystone.img
node tools/cfspool.mjs put build/cf-dhrystone.img dhrystone build/ia16-dhry/DHRY
node tools/at-probe.mjs --cf-image build/cf-dhrystone.img --ram 4M \
  --command '/spool/dhrystone 30000'
```
