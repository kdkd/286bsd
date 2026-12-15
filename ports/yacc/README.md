# Berkeley yacc on 286BSD

The FreeBSD 2.2.8 parser generator builds LR tables, a C parser, a token
header with `-d`, and a state report with `-v`. It runs on a split CF
system with at least 4 MiB of RAM and a kernel that can load 48 KiB
executables. Temporary parser data goes to CF under `/usr/tmp` by default.

Build with GCC IA-16. On macOS, the DOSBox-X wrapper can build the same
target. [GCC IA-16 instructions](../../docs/ia16.md)

```sh
make test-ia16-yacc
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/yacc.img
node tools/cfspool.mjs put build/yacc.img yacc build/ia16-yacc/yacc
node tools/cfspool.mjs put build/yacc.img calc.y ports/yacc/calc.y
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=4M DISK=build/yacc.img
```

In the guest, generate and compile the example calculator entirely in
286BSD.

```sh
cd /usr
./yacc -Ndv -b calc calc.y
cc -o calc calc.tab.c
echo '(2+3)*4' | ./calc
```

The last command prints `20`. `-N` emits a compact parser for the bundled
C compiler, with signed 16-bit semantic values and a stack of 64 entries.
Use the default `yy` symbol names and simple C actions. The compact
parser returns on the first syntax error. Its grammar and tables need
to fit the native compiler's source and global initializer limits.
The normal output mode retains the historical parser skeleton for
cross-compilation with GCC IA-16.

The imported source and manual retain the original license. This
product includes software developed by the University of California,
Berkeley and its contributors.
[FreeBSD 2.2.8 yacc sources](https://cgit.freebsd.org/src/tree/usr.bin/yacc?id=8eb115465a9db8d2a05eaf5244d6e5e8a54087c2)
