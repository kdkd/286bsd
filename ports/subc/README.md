# SubC on 286BSD

SubC is Nils M. Holm's small C compiler. This port uses the 8086 backend
from `subc-20220127.tgz` and emits assembly for 286BSD's native `as`.
It adds structures and unions to the available C toolchains. The compiler
and the programs it produces require a split CF build with extended RAM.
Allow 4 MiB in QEMU. The [SubC project](https://www.t3x.org/subc/index.html)
documents the language subset.

Build the initial compiler with GCC IA-16 and NASM.
[macOS toolchain instructions](../../docs/ia16.md#use-the-dos-toolchain-from-macos)

```sh
make ia16-subc
make test-ia16-subc
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/subc.img
node tools/cfspool.mjs put build/subc.img subc build/ia16-subc/subc
node tools/cfspool.mjs put build/subc.img subc-286.inc build/ia16-subc/subc-286.inc
node tools/cfspool.mjs put build/subc.img example.c ports/subc/example.c
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=4M DISK=build/subc.img
```

In the guest, compile and assemble the example.

```sh
cd /usr
./subc example.c > example.s && as -O -b -o example example.s
./example
echo $?
```

The example prints a message and returns 42. Keep `subc-286.inc` in
the current directory, or pass its directory to `as -I`. It is generated
from the same shell build as the compiler and contains the worker entry
addresses. Generated programs can call `puts` and use `argc` and `argv`.
The test suite compiles a 7,618-byte C source file to a native executable
entirely in the guest. The compiler provides space for 320 symbols and
4 KiB of symbol names in each source file. An identifier can contain up
to 40 characters.

Copy the headers from `build/ia16-subc/include` to
`/usr/local/share/subc/include` to use `<stdio.h>`, `<stdlib.h>`,
`<string.h>`, and `<ctype.h>`. SubC programs can use file streams and
heap allocation through 286BSD's shared libc, along with byte strings,
memory copies, and ASCII character tests. Call `printf`, `fprintf`, and
`snprintf` by name so the compiler can pass the number of arguments to
the formatter.

The startup code allocates a 4 KiB stack for C functions. Define
`SUBC_STACK_BYTES` before including `subc-286.inc` when a program needs
a different stack size.
Automatic scalar variables can be initialized from expressions and
function calls. Initializers run in declaration order.
Use `unsigned char` for an unsigned byte. Plain `char` uses the
same representation in SubC. A literal zero can be assigned to a pointer,
returned from a pointer-valued function, or passed as a pointer argument
to a function with a prototype.
Function prototypes can omit parameter names. Function definitions
require names for their parameters.
`goto` can jump forward or backward to a label within the same function.
Label names are separate from local variable names.
`sizeof` accepts unary operands without parentheses, including
`sizeof buffer` and `sizeof *pointer`. It includes the terminator in
string literal sizes and does not evaluate the operand at runtime.

Pass build-time definitions with `-DNAME` or `-DNAME=value`, remove them
with `-UNAME`, and add header directories with `-I dir` or `-Idir`.
`-D` and `-U` take effect in command line order. Each invocation accepts
eight macro options and eight directories. A bare definition has value `1`.
Quoted includes search the including file's directory first. Includes
then search the `-I` directories in order before using the bundled headers.
Headers can use `#if` and `#elif` with integer expressions, object-like
macros, and `defined(NAME)`. Undefined names evaluate to zero, and
`&&` and `||` short-circuit during evaluation.
Backslash continuations join source lines in both LF and DOS CRLF files.

```sh
subc -DVERSION=2 -I include src/main.c > main.s
as -O -b -o program main.s
```

The compiler buffers assembly output in 512-byte chunks. In a 4 MiB QEMU
guest, compiling one source to 35,777 bytes of assembly took 0.15 seconds
and wrote 141 ATA sectors. The preceding compiler took 25.63 seconds and
wrote 71,555 sectors for byte-identical output.

## Build from several C files

Compile each file with a distinct module number from 1 through 999.

```sh
./subc -c 1 main.c > main.s
./subc -c 2 helper.c > helper.s
```

Put the runtime and the generated files in an assembly source such as
`program.s`. One C source file must define `main`.

```asm
%include "subc-286.inc"
%include "main.s"
%include "helper.s"
subc_program_end:
```

Run `as -O -b -o program program.s` to combine the files and resolve
references between them. Each module has its own static symbols, so
two files can use the same static variable or function name.

## Rebuild the compiler inside 286BSD

To start from FreeDOS with the compiler, its headers, and its source
already present, build the split image with `DOS_SPLIT_SUBC=1`.

```sh
make dos-cf-split DOS_SPLIT_SUBC=1
```

Use `make dos-cf-split-xtide DOS_SPLIT_SUBC=1` for an XTIDE controller.
Boot the resulting `286NET.COM` and `286NET.IMG` together. SubC is on
the default PATH, and `/usr/src/ports/subc` contains the files needed to
rebuild it. SubC looks for headers in `/usr/local/share/subc/include`
first, then in the source tree.

Use `subcc` to compile and link one or more C files in a single
command. It accepts `-D` and `-I`, uses a temporary directory under
`/usr/tmp`, and defaults to the output name `a.out`.

```sh
subcc -I include -o example main.c helper.c
./example
```

Use `subcc -c main.c` to write `main.o` and compile each source
independently. Link the resulting text-form SubC objects with
`subcc -o example main.o helper.o`.

For larger programs, add `-msplit` to give the program separate
instruction and data segments. The loader clears uninitialized global
data at startup, so large zero-initialized arrays take memory only when
the program runs.

```sh
subcc -msplit -I include -o example main.c helper.c
file example
size example
```

Use `subcc -msplit -c file.c` to compile a split object. Pass
`-msplit` again to link those objects, optionally alongside C sources.
In a Makefile, use `CC = subcc -msplit` for both compilation and linking.

The split executable format holds up to 65,535 bytes including its
header. Code must fit above the startup routines in the 64 KiB code
segment. Initialized data and BSS together can occupy up to 32,767 bytes
in the file format. The data bank also needs room for the stack and heap
when the program runs, and smaller RAM configurations have smaller banks.

For a program that includes `<unistd.h>` and calls `getopt`, build the
option parser with the program.

```sh
subcc -o example main.c /usr/src/ports/subc/getopt.c
```

You can also compile `getopt.c` once with `subcc -c` and link `getopt.o`
into each program that uses it.

The SubC runtime includes `open` from `<fcntl.h>` and descriptor I/O
from `<unistd.h>`. Use `lseek` for offsets that fit in a signed
16-bit integer. For larger offsets, pass two words to `lseek32`
with the least significant word first. On success it returns zero
and updates both words with the resulting file position.
The `stat` and `fstat` functions in `<sys/stat.h>` report the mode
and the file size as `st_size[0]` and `st_size[1]`, low word first.
`getdirentries` in `<sys/dirent.h>` reads directory records into a buffer.
Advance by each record's `d_reclen` to find the next record. The file number
and the starting position returned through `base` each use two words, low
word first.
OR `DIRENT_ONE` with the buffer size to read at most one record.
`getdirfsid(path)` returns comparable mount identifiers for directories and
returns `-1` if the directory cannot be resolved.

SubC uses byte alignment for character fields and two-byte alignment for
integer and pointer fields. Rebuild modules that share C structs together
when upgrading from a compiler that padded each field to a word boundary.

`subcc -E` or `subc -E` expands includes, object-like macros, and conditional
directives. Both accept `-D`, `-U`, and `-I` and write to standard output.
`subc -E -` reads from standard input.
`subcc -E -o output.c` writes to a file and preserves existing output
if preprocessing fails.

`make test-subcc-configure` runs the bundled GNU Autoconf 2.13 example
with `CC=subcc` and `CPP='subc -E'`, then builds, runs, and stages the
resulting program.

`__FILE__` and `__LINE__` refer to the active source file, including
the location where a macro is expanded. A `#line` directive changes
the reported location. Quoted includes still resolve relative to the
file on disk.

To rebuild SubC itself, copy the source files into a writable directory.

```sh
mkdir -p /usr/tmp
cp -R /usr/src/ports/subc /usr/tmp
cd /usr/tmp/subc
cp /usr/bin/subc .
make -f SubCmakefile rebuild
```

Run `make test-subc-self` to seed a raw CF image, rebuild all 13 compiler
source files twice in an 8 MiB QEMU guest, and build a sample with the
result. The second in-guest build must reproduce the first one byte for
byte.
The initial seed uses the host C compiler and NASM. The in-guest rebuild
uses SubC and the 286BSD assembler.

SubC reads source and headers in 128-byte blocks. Compiling its
`expr.c` in an 8 MiB QEMU guest took 784 system calls with buffering,
down from 29,184. The text and data assembly checksums matched.

`make subc-self` leaves the seed and its source in `build/subc-self`.
On a raw CF server or a split FreeDOS build with at least 1,920 KiB of
extended memory, copy
`subc`, `SubCmakefile`, `link-subc.s`, both `.inc` files, and the files
from `src` into a writable working directory. Install the headers from
`include` under `/usr/local/share/subc/include`. In the working directory,
run the following command.

```sh
make -f SubCmakefile rebuild
```

The rebuilt compiler is `subc.new`. `make rebuild` prints progress during
the native assembler passes. For manual split builds,
`subc -s module source.c data.s` writes data assembly to `data.s` and code
assembly to standard output. `link-subc.s` shows how to combine those
files and reserve BSS without storing zeroes in the executable.

The FreeDOS smoke test also uses the rebuilt compiler to build the
unmodified FreeBSD 2.2.8 `file2c` source from `/usr/src/freebsd-2.2.8`.
The executable reads binary input with `getchar` and emits C array data.

The port includes the front end and 8086 backend from the public domain
source archive, with the CC0 notice. Archive SHA-256
`3326d9ddd97a4284c3b978a84ce827f5fb5ad89d173d95f650e6ee5a68248adf`.
[Upstream source and license](https://www.t3x.org/subc/index.html)
## Run the standalone compiler from Ash

`make cf-ash-toolchain` builds a split CF image with Ash, SubC, mininasm,
and a native compiler driver at `/usr/bin/cc`. Boot it with extended
memory, mount the sources with `srcmount`, and run `ash -i`. Use `-E`
for preprocessing, `-c` for object output, or `-S` for assembly. Options
`-D`, `-U`, `-I`, and `-o` can appear before or after the source file.
With `-c` or `-S`, pass several sources without `-o` to write one output
per source in the current directory. A failed source keeps its prior
output, and the driver continues compiling the other sources.

```sh
cc /usr/src/ports/subc/sample.c -o demo
./demo
```

`cc -S` writes a `.s` file in the current directory unless `-o` gives
another path. The assembly includes the startup code and can be passed
directly to `mininasm`.

`cc -M` writes one make dependency rule per C source to standard output.
Each rule lists the source and the headers found by the preprocessor,
including nested includes. For a single source, `-o` can save the rule
to a file.

Link C sources and combined SubC objects with `cc`, for example
`cc -o demo main.c helper.o`. The driver also reads explicit archive
paths created by `ar q`, such as `cc -o demo main.c ./libhelper.a`.
`cc -o demo main.c -L./lib -lhelper` looks for `libhelper.a` in the
`-L` directories in order, then in `/usr/lib` and `/lib`. Each archive
supplies objects for unresolved symbols as the linker reaches it. Place
an archive after the files or libraries that use it. Use `subcc -msplit`
to link programs with separate instruction and data segments.

For a static library, set `LIB`, `SRCS`, and `CC=/usr/bin/cc` in a
Makefile and include `<bsd.lib.mk>`. Run `make` to build `lib${LIB}.a`,
or `make DESTDIR=/usr/stage install` to stage it under
`/usr/stage/usr/local/lib`. Run `make depend` to record active headers
in `.depend` so that editing a header triggers a library rebuild.
With current dependency records, a rebuild compiles the source files
affected by the edit and retains the other members in the archive.
The `lib${LIB}.a.flags` file records the source list and compiler options
for the published archive. `make clean` removes it with the library.
On the 6 MHz IBM AT, building an archive with `fold`, `fmt`, and a small
helper took 35.24 seconds. Recompiling the helper after a header edit
and retaining the other two members took 18.20 seconds.

For a program that links against that library, include `<bsd.prog.mk>`
and set `LDFLAGS=-L/path/to/library` and `LDADD=-lhelper`. Set
`DPADD=/path/to/library/libhelper.a` so `make` relinks the program
when the archive changes. Use `CC=/usr/bin/cc` for archive linking.

On the 6 MHz IBM AT, `make -q` detected that a library rebuild made the
program stale. The executable returned 38 before the header edit and
71 after relinking. ATA reported zero transfer errors.

`make test-ash-toolchain` also runs the bundled Autoconf 2.13 example
with Ash, the standalone driver, and the split-text BSD `sed`.
`configure` finds `cc` and the executable `/lib/cpp` through its normal
checks. The latter runs the same SubC preprocessor as `cc -E`. It accepts
`-D`, `-U`, and `-I`. It reads standard input when the file is omitted
or given as `-`. The test builds
`buildhello`, installs it under `DESTDIR`, and runs both copies.
