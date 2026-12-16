# Compile and share a native program

The disk-loaded console starts in `/root` with `README` and `hello.c`.
Run `cc hello.c` and `./a.out` to compile and run the example.

```text
write demo.c #include <stdio.h>
append demo.c int main(void) {
append demo.c int width = 6;
append demo.c puts("Hello from the 80286.");
append demo.c return width * 7; }
cc -o /tmp/hello demo.c
size /tmp/hello
nm /tmp/hello
od /tmp/hello
/tmp/hello
echo $?
ar t /lib/libc.a
```

The program prints its message and exits with status `42`. A second
Telnet user can run the same file. Plain `cc demo.c` builds `./a.out`
for the current shell. The compiler accepts `int main()`,
`int main(void)`, and `int main(int argc, char **argv)`. The disk-loaded
compiler uses the parameter names in ANSI and K&R declarations of
`main`. An `int`
declaration can name several variables and optionally initialize each one.
The disk-loaded compiler supports 16 scalar slots per function and up to
five parameters per helper. The helper table fits 16 names of 15 bytes
or at least 32 short names such as `f0` through `f31`. A prototype such as
`int step(int);` lets an earlier function call `step` before its
definition. Helpers can appear before or after `main`. Parameter names
are optional in prototypes. Other
builds support eight scalar slots and four helpers with two parameters
each. The disk-loaded compiler accepts `char *` parameters and locals
alongside integers. Assign
an array, array element address, string literal, argument, zero, or the
result of a helper declared to return `char *`. Use
`p[i]`, `*p`, `p++`, or `p--`, and pass these pointers to file and string
routines. `strchr` and `strrchr` return the first or last matching byte,
including the terminating NUL. A missing character returns a null pointer.
For example, `while (*p) putchar(*p++);` prints a string.
Use `int *` for locals, helper parameters, and helper return values that
point to 16-bit words. Index, dereference, or increment them, and use
`&p[i]` to pass a shifted pointer to another helper.
Local arrays support `a[i]++` and `a[i]--` with the same bounds checks
as reads and assignments.
Use `p[i]++` or `p[i]--` to update an element through a byte or word
pointer. The index is evaluated once and the expression returns the old value.
The compiler supports `__builtin_add_overflow`, `__builtin_sub_overflow`,
and `__builtin_mul_overflow` for signed `int`. Each stores the low word
through its third argument and returns 1 on overflow or 0 otherwise.
On a disk-loaded build, `execl(path, arg0, ..., 0)` starts a native
executable in the current process. Use `execv(path, argv)` to forward
all or part of its argument vector. `execvp(file, argv)` searches `PATH`
for a native executable. A custom vector holds up to sixteen arguments and
a null terminator. The shell and these calls allow 160 bytes for the
argument strings, including their terminating NULs. The calls preserve
descriptors, file offsets, the working directory, and pending input.
Native C can use `getenv(NAME)` to read a snapshot of exported shell
variables, the login's `HOME` and `PATH`, and the terminal's `TERM`. The
snapshot survives `fork()` and program replacement and stays with a
background job when the shell changes.
See `man 3 execl` for the path and argument rules. [FreeBSD 2.2.7 exec(3)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.7-RELEASE&query=exec&sektion=3)
`fork()` starts a child in a free worker slot and copies the parent's
data into its own arena. The split CF shell shares worker slots across
terminals. Parent and child share open file descriptions and their
file positions.
Use `waitpid(pid, status, 0)` to collect a child, or `WNOHANG` to check
without waiting.
Use `kill(pid, signal)` from `<signal.h>` to signal a direct child.
The supported signals are `SIGINT`, `SIGKILL`, `SIGTERM`, `SIGSTOP`, and
`SIGCONT`. Signal 0 checks whether the child still has a process slot.
See `man 2 kill` for return values.

When a program has separate instruction and data segments, `fork()`
shares the read-only instruction bank. A child keeps that mapping if
its parent exits or runs `execv`. `top` includes the instructions in
each process row and counts them once in the memory summary. With a
parent and child held in QEMU, resident memory fell from 205 KiB to
146 KiB and both processes still showed 71 KiB in their rows.

`pipe(fd)` gives native programs a read descriptor in `fd[0]` and a
write descriptor in `fd[1]`. The two workers can transfer data concurrently
through a 512-byte queue. Readers see EOF after the last writer closes
and the queue drains. A native worker that writes after the last reader
closes receives `SIGPIPE`. Its parent can collect signal 13 with `waitpid`.
On a `make cf-ash` image, add the process library to your C source to
call `system(command)`, `popen(command, mode)`, and `pclose(stream)`.
`system(NULL)` checks whether the executable shell runs. Use `r` to
read the child's output or `w` to feed its input. `system` and `pclose`
return the encoded wait status, with the exit code in the high byte.

```sh
srcmount
cat /usr/src/lib/libc/process.c demo.c > demo-build.c
cc -o demo demo-build.c
```

Local variables use stack frames, so helpers can recurse. A function can
use fixed arrays with checked indices, up to 768 bytes in total on the
disk-loaded builds and 512 bytes on the other builds. On disk-loaded
builds, use constant expressions such as `char data[ROWS * COLS]` for
array lengths. The AT CF and
disk-loaded CF builds accept up to four arrays per function.
Disk-loaded C accepts mixed declarations such as `int a[2], *p=a, n=2;`.
Disk-loaded builds accept `void` helpers with bare `return;` or an
implicit return at the end of the body.
The other builds accept one. The compiler handles assignments,
`if` / `else`, `while`, `for (;;)`, `break`, `continue`, and `return`.
On the AT CF and disk-loaded CF builds, `for` clauses accept assignment,
conditions, and postfix increment or decrement on integer locals.
A `switch` can contain up to eight integer
or character cases, including fall-through, with two levels of nesting.
An `exit(status)` statement can terminate a program from a helper function.
Conditions support short-circuit `&&` and `||`. Expressions support
parentheses, unary minus, unary `!`, arithmetic, character
constants, decimal, octal, and hexadecimal literals, and function calls.
The disk-loaded compiler also supports `<<`, `>>`, `&`, `^`, `|`, and unary `~`.
Use `sizeof` with supported types, variables, local arrays, and literals.
It returns 80286 byte counts, including the terminating NUL of a string literal.
On disk-loaded builds, `short`, `short int`, `ssize_t`, and `pid_t`
use the same signed 16-bit representation as `int`.
File-scope `typedef` can give these types up to eight aliases.
An alias name is reserved throughout its translation unit. A quoted
header can supply these declarations, one per line.
Quote source and output paths with spaces when invoking `cc` or `as`.
On disk-loaded builds, adjacent literals form one string, including in
`sizeof`, literal `printf` formats, and string macro definitions.
The disk-loaded compiler accepts identifiers up to 15 characters.
Integer variables support `+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `^=`, `|=`,
`<<=`, and `>>=`. These operators also update array elements and values
through pointers in statements.
Assignments and postfix increments of integer variables can also yield
values inside expressions, as in `while ((ch = getchar()) != EOF)`.
Native `printf` statements accept literal formats with `%d`, `%u`, `%s`,
`%c`, and `%%`, with up to eight arguments.
Comparisons and short-circuit `&&` and `||` can appear in integer
expressions and produce `0` or `1`.
In a pointer initializer, assignment, return, or argument, `?:` selects
between pointers with the same element width.
Right shifts of negative integers preserve the sign bit.
The known headers are `stdio.h`,
`stdlib.h`, `string.h`, `unistd.h`, and `sys/types.h`. Programs can take up to
seven arguments. On disk-loaded builds, `getopt(argc, argv, "a:b")` handles
grouped short options and required arguments. The compiler links the
parser and its option state into programs that use it.
The native `<ctype.h>` functions classify ASCII letters, digits and
whitespace, and convert letter case.
Use `<limits.h>` for the byte and integer bounds the bundled compiler
supports. The compiler treats a plain `char` as an unsigned byte.
GCC IA-16 uses its selected `char` signedness and also sees the long
integer bounds in the same header.
The disk-loaded compiler accepts `unsigned char` locals, arrays, and pointers.
Its `<string.h>` includes `strstr`, `strcpy`, `strncpy`, `strcat`, `strncat`,
`memchr`, `memcmp`, `memcpy`, `memmove`, and `memset`.
The disk-loaded shell accepts single and double quotes and
backslash escapes in native arguments, executable paths, and redirection
paths. Use `''` to pass an empty argument. The disk-loaded compiler packs
macro definitions into a 204-byte table. Alongside the two built-in
definitions, it can hold 26 one-letter and eight two-letter names, or
nine 15-character names. Macros from included headers share that space.
Put macro definitions before C
declarations. Use integer constants for expressions and array bounds.
String macros work as character pointers, byte-array initializers, and
operands of `sizeof`. The size includes any embedded NUL bytes and the
terminating NUL.
On that shell, a final unquoted `&` backgrounds a native command with
arguments. Use `jobs` and `wait PID` to check the job and its exit status.
On CF builds, `man cc`, `man sh`, and `man intro` load their entries
from the root filesystem on demand.

The runtime uses a project-specific flat executable format and a
fixed layout. Split-shell CF builds accept native ABI 7 and later.
Rebuild older programs with the bundled compiler or assembler.
The ROM tree exposes the actual startup bytes in `/lib/crt0.o`
and the runtime routines `puts`, `fputs`, `putchar`, `getchar`, `atoi`,
`strlen`, `strcmp`, and `sleep` in `/lib/libc.a`. The compiler binds those
routines directly. String routines accept literals and `argv[index]`.
The disk-loaded `strlcpy(dst, src, size)` returns the source length.
A return value of at least `size` signals truncation. A size of zero
measures the source. `strnlen(src, size)` counts up to `size` bytes.
These routines, `strstr`, and `memchr` use the shared worker library.
`fputs` accepts `stdout`, and disk-loaded builds also accept `stderr`.
On disk-loaded builds, `getc(stdin)` and `fgetc(stdin)` read the same
standard input stream as `getchar()`.
`fdopen(fd, mode)` wraps an open descriptor and shares its position.
Mode `w` keeps existing data and mode `a` appends stream writes.
Close the stream with `fclose` to close the underlying descriptor.
The shared `fputs` writes strings to standard output in blocks. In
QEMU, writing 2,880 bytes to a CF file took 22 ATA sector writes,
down from 5,761, and produced the same checksum.
The built-in runtime writes `puts` output in 128-byte blocks. The same
file took 70 sector writes with `puts`. The routine still works when the
shared library is unreadable.
The disk-loaded compiler can pass local arrays to `strlen`, `puts`, and `atoi`.
The disk-loaded compiler supports `logwrite(message)` to append a message
to the kernel log. It returns zero on success and accepts a NUL-terminated
message in a readable buffer of at least 72 bytes.
Native programs can look up their process, parent, user, and group IDs
with `getpid()`, `getppid()`, `getuid()`, and `getgid()`.
On disk-loaded builds, `geteuid()` and `getegid()` report the effective
IDs. A process uses the same account for its real and effective IDs.
[BSD getuid(2)](https://man.freebsd.org/cgi/man.cgi?manpath=2.9.1+BSD&query=getuid&sektion=2)
The disk-loaded server exposes IPv4 sockets, DNS lookups, and poll to
native programs. See [the networking reference](rebuilding.md#program-network-clients-and-servers).

On disk-loaded builds, `gettimeofday(buf, 0)` reads the AT clock as UTC.
The `int[4]` buffer holds the low and high words of the unsigned seconds
since 1970, then two zero words for microseconds. The clock covers 1980
through 2079 at one-second resolution. The prototype is in `<sys/time.h>`.
Set the clock from the root console with `date YYMMDDHHMM[.SS]`.
The RTC is set in UTC, with years 80 through 99 treated as 1980 through
1999 and years 00 through 79 treated as 2000 through 2079.

Native programs have four additional descriptors and inherit the shell's
working directory. On the AT CF and disk-loaded CF builds, `chdir(path)`
changes the calling program's directory, including for relative `open`
calls. `getcwd(buf, size)` writes the path and returns `buf`, or returns
zero when the buffer is too small. The shell keeps its own directory.
Native programs can read stock files and the mounted source volume.
On disk-loaded builds, open a directory with `O_RDONLY` and read it with
`getdirentries(fd, buf, size, basep)`. It returns complete, four-byte-aligned
records, or zero at the end. The directory can be rewound with
`lseek(fd, 0, SEEK_SET)`. The record layout and file type constants are
in `<sys/dirent.h>`. The guest compiler can pass an integer array as the
buffer and a two-word array for the base position.
[FreeBSD 2.2.8 getdirentries(2)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=getdirentries&sektion=2)
On these CF builds, `stat(path, buf)` and `fstat(fd, buf)` return the
file type and a 32-bit byte count. `<sys/stat.h>` describes the layout.
The guest compiler can pass an `int[3]` buffer and read the type, the
low size word, and the high size word in that order.
Native `mkdir`, `rmdir`, and `unlink` use the same writable directories
as the shell. `rmdir` requires an empty directory, and `unlink` keeps an
open descriptor valid until it closes. `mkdir` uses the filesystem's
existing access rules for shared directories and account homes.
On disk-loaded builds, `rename(old, new)` moves or replaces a regular file
within one writable filesystem. CF replacements use the same recovery
journal as `mv` when the files are in different groups.
In shared `/tmp` and their own home, they can create, truncate, append to,
and update regular files up to 511 bytes. `open` accepts `O_RDONLY`,
`O_WRONLY`, `O_RDWR`, `O_CREAT`, `O_EXCL`, `O_TRUNC`, and `O_APPEND`.
Access follows the account's home and shared directory boundaries.
On disk-loaded builds, `dup` and `dup2` let two descriptors share an
open file or socket and its current position. A duplicate remains
usable after the original descriptor closes.
Use `dup2` with destination 0, 1, or 2 to redirect standard input,
output, or error before calling `execl`.
Open descriptors follow shell renames and keep an unlinked file alive
until its last descriptor closes. `read` and `write` carry bytes,
including CRLF and binary data. Standard error goes directly to the
terminal during a pipeline.
On disk-loaded builds, native stdio writes LF to files and pipes.
The terminal expands a bare LF to CRLF at display time.

The disk-loaded shell can attach large inputs from CF or FAT16 directly
to native programs with `< FILE`. Programs can read, seek, inspect, and
close fd 0. The file stays open while a background job is asleep or
swapped out. For example, `tar -tf - < /spool/backup.tar` lists an archive
through standard input.

`pax -w -X -f /spool/backup.tar /mnt` archives the directory and its mount
points while leaving out the files on mounted volumes. Name a mounted
directory as its own operand to archive its contents.

`lseek` accepts `SEEK_SET`, `SEEK_CUR`, and `SEEK_END` for regular files.
The guest's signed 16-bit `off_t` can represent seek results through
32767. A failed seek leaves the descriptor's offset alone. A write past
EOF zero-fills the gap in a writable RAM file. `ftruncate` shrinks or
zero-extends a writable file within the limits of `off_t` and its
filesystem. It preserves the offsets of open descriptors.

Use `lseek32(fd, offset, whence)` on disk-loaded builds for positions
past 32,767 in spool and FAT16 files. Pass the signed displacement in an
`int[2]` array, low word first. The call returns zero and replaces
the array with the absolute position. See `man 2 lseek32`.
`ftruncate32(fd, length)` accepts the same low-word-first representation
for file lengths up to 65,535 bytes on writable CF volumes.

`isatty(fd)` identifies terminal descriptors. `ioctl(fd, TIOCGWINSZ, buf)`
returns four little-endian 16-bit fields in an eight-byte buffer. The
fields hold rows, columns, horizontal pixels, and vertical pixels in that
order. Pixel sizes are zero. The guest C compiler uses a `char[8]` array
for this call. The result tracks Telnet window size updates.
On disk-loaded builds, native programs can open `/dev/tty` for direct
access to their session's terminal. It remains usable while the shell
redirects standard input or output. The descriptor supports read, write,
duplication, window-size queries, and `poll()` on the server image.

```text
cc -o fdcat /usr/src/usr.bin/fdcat/fdcat.c
./fdcat /etc/hosts /etc/passwd
echo from stdin | ./fdcat
cc -o fdappend /usr/src/usr.bin/fdappend/fdappend.c
echo more text | ./fdappend notes
cc -o fdlast /usr/src/usr.bin/fdlast/fdlast.c
./fdlast /etc/services 80
cc -o ttysize /usr/src/usr.bin/ttysize/ttysize.c
./ttysize
```

Run `./ttysize -w` to query again on each key and press `q` to exit.

The runtime's `sync()` commits the mounted disk snapshot when present.
The compiler supports computed argument indices and reads individual bytes
with `argv[index][byte]`. Out-of-range argument indices yield an empty
string, and out-of-range byte indices yield zero.
`getchar` reads from the foreground terminal and
treats Ctrl-D as EOF. It can also read a file through `<` or the previous
command’s buffered output through `|`.
`ar t`, `size`, `nm`, `od`, and `strings` inspect real data.
`ar t` and `ar p` stream library archives from CF.
On disk-loaded shells, `strings -fo -n 6 /mnt/dos/PROGRAM.EXE` extracts
printable runs with filenames and decimal byte offsets.
`objdump -d` disassembles common instructions emitted by the C compiler.
On the split CF shell, `size`, `nm`, and `objdump -d` also read extended
executables from `/spool` and `/mnt/dos`.
The symbols and executable format are specific to this toolchain.

```text
cc -o fold /usr/src/usr.bin/fold/fold.c
echo 12345678 | ./fold 3
```

The guest-buildable `fold` adapts the FreeBSD 2.2.8 display-column logic
and accepts its width as a positional argument. The split CF install
also includes a streaming `fold` in `/usr/bin`. Use `fold -w 72 file`
to set the width or `fold -bw 72 file` to count bytes.

Run `du -sk /spool` for a directory total in 1 KiB units. By default `du`
reports totals for each directory in 512-byte units. Use `-a` to include
individual files, `-s` for a total per operand, or `-d 1` to show the
operand and its immediate subdirectories. Add `-c` for the combined
total of all operands. It sums file lengths
rounded up to 512 bytes, including large DOS files under `/mnt/dos`.
`du -x` stays on the filesystem of each operand. For example, `du -sx /mnt`
skips the DOS partition, and `du -sx /mnt/dos` counts it.
If a path is too long to visit, `du` reports a partial total and exits with
status 1.
`df` reports the spool's free allocation slots.
[FreeBSD 2.2.8 du(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=du&sektion=1)

`diff [-u|-U LINES] OLD NEW` compares two regular files up to 65,535 bytes each.
It skips common lines at both ends and writes one change hunk. The
default is normal format, and `-u` writes unified format with up to
three lines of surrounding context. Use `-U LINES` to set the context
from zero to 9,999 lines. Its status is zero for identical files, one
for differences, and two on error.
`patch OLD [DELTA] > NEW` applies normal or unified hunks for one file and
checks removed text and context against the original. It supports line
numbers through 65,535. Omit `DELTA` to read the patch from standard input.
Use `patch -o NEW OLD DELTA` to write to a temporary file beside `NEW`
and rename it into place after every hunk succeeds. `NEW` can be `OLD`
on a writable filesystem.

The disk-loaded compiler accepts up to five arguments per C helper.
Each argument can be an integer or a near character pointer.
Each process has private storage for up to eight file-scope `int`
scalars or arrays of `char` or `int`, with constant initializers.
It accepts up to eight nested `#ifdef`, `#ifndef`, and `#if` conditions,
with `#elif`, `#else`, and `#endif`. `#if` and `#elif` accept `defined(NAME)`
and signed 16-bit expressions with C precedence, including arithmetic,
shifts, bitwise operations, comparisons, and short-circuit `&&` and `||`.
Use `#define` before C declarations for numbers, strings, and empty flags.
A backslash at the end of a line joins it to the following line, including
inside quoted literals and configuration headers.
Use `#line NUMBER "filename"` to set the line number used by compiler
diagnostics. It accepts numbers from 1 through 65,535 and an optional
quoted filename.
Use `#undef NAME` to remove a definition and free its slot. The command
line accepts `-DNAME[=VALUE]` and `-UNAME` in order. An active `#error`
prints its message and stops compilation. A quoted include can read these
directives from a configuration header up to 1,023 bytes. The compiler
searches beside the source first, then in up to four directories named
with `-I DIR` or `-IDIR`. An angle-bracket project header searches those
directories directly. Built-in system headers are read from `/usr/include`.
The compiler predefines `__286BSD__` and
`__i286__` to 1. The same definition and removal options apply to them.
Macro names can contain up to 15 characters. The number of definitions
that fit depends on their name lengths.

For a small program, put a rule such as `demo: demo.c` or `demo: demo.s`
in your `Makefile`. Tab-indented recipe lines run shell commands. Prefix
a command with `@` to suppress its echo. The disk-loaded shell prepares
a recipe's prerequisites from left to right, building those with their
own rules. A target with a recorded modification time is current when it is
strictly newer than all its dated prerequisites on `/spool` or `/mnt/dos`.
Equal or unavailable timestamps trigger
a build. Missing prerequisites and cycles stop the build.
Disk-loaded shells support pipes and redirection in recipes when `make`
runs directly. Each rule or recipe line
can use up to 159 bytes. Recipes expand `$(NAME)` and `${NAME}` from
`NAME = value` assignments, with `CC` set to `cc` by default. Use `$@` or
`${.TARGET}` for the target and `$<` or `${.IMPSRC}` for its first
prerequisite. `$>`, `${.ALLSRC}`, and `$+` list all prerequisites.
`$^` lists each prerequisite once in its original order. Use `$$` for a
literal dollar sign.
List rules after `.PHONY:` to run them regardless of file timestamps.
List default targets after `.MAIN:` to select them when invoked without
an explicit target. They build in the listed order.
Use `.include "FILE"` to load a fragment relative to the including
Makefile. A command-line assignment such as `make CC=cc all` overrides
manifest and environment values. Put assignments before the target and
quote values containing spaces. The manifest, fragments and assignments
must fit in 1,271 bytes together. If a file exceeds the read buffer,
`make` skips full-line comments and unquoted, unescaped comments on
rules and assignments. Recipe and directive lines keep their text.
A trailing backslash joins rule or assignment lines, and `#`
starts a comment on those lines unless escaped. Use `make -n` to preview
the commands that would run or `make -s` to run recipes without echoing
the commands. The 159-byte limit applies after expansion.
Use `make -C DIR` to find the manifest and run the build from DIR.
List several targets after `make` or group them in a rule with no recipe.
They build in order and stop on failure.
An implicit compile or assembly rule also expands variables in its
single source pathname.
[FreeBSD 2.2.7 make(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.7-RELEASE&query=make&sektion=1)

```makefile
CC = cc
demo: demo.c
	$(CC) -o $@ $<
```
