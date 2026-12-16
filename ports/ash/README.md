# Almquist shell

This optional port builds the BSD-derived Almquist shell from ELKS 0.9.2
for split-shell CF images with extended memory. The source retains the
historical Bourne shell syntax, including shell functions, loops, pipes,
command substitution and here documents. The 286BSD port passes exported
variables to external programs through `execve`.

Build from the repository root using GCC IA-16 and NASM. The images and
test suite also use the IA-16 toolchain's `ar` for the regex library.
[macOS toolchain instructions](../../docs/ia16.md#use-the-dos-toolchain-from-macos)

```sh
make ia16-ash
make test-ia16-ash
```

The executable and license are in `build/ia16-ash`. Copy `ash` and its
license to the CF card. For example, after placing the executable at
`/usr/ash`, run either of these commands.

```sh
/usr/ash -c 'for name in BSD 286; do echo "$name"; done'
/usr/ash ./script.sh
/usr/ash -i
```

The interactive prompt supports backspace, Ctrl-W to erase a word,
Ctrl-U to erase the line, and Ctrl-D to exit from an empty line. The
port uses the kernel's ten file descriptors and supports `command -v`
and the exit trap. Its `printf` builtin handles strings longer than the
kernel's native argument buffer, subject to the shell's available memory.
Use the resident login shell for the commands built into 286BSD.
The kernel has no user signal handlers or terminal process groups.

Use `make cf-ash` to build `build/cf-ash.img` with an executable at
`/bin/sh` and the FreeBSD 2.2.8 `basename`, `cat`, `dirname`, `env`, `head`,
`sed`, `sort`, `uname`, `uniq`, and `wc` in `/usr/bin`. The standalone
`sleep` accepts fractional seconds and works in Ash scripts and jobs.
The image also includes a native
`grep` using the FreeBSD 2.2.8 regex library and a one-column `ls` with
`-a`, `-A`, `-d`, `-i`, `-p`, and `-r`. Scripts can use
`mkdir -p`, `rm -rf`, and `rmdir` on writable filesystems.
`mv` renames files within a writable filesystem and `chmod +x` marks
files on the writable CF filesystem as executable.
Run `ee file` to use the Easy Editor in an ANSI terminal. `man ee`
lists the keyboard commands and how to save.
Run `ash -i` for an interactive shell or `man ash` for its command
reference. The image includes a `man` command that works inside Ash and
searches both the packaged pages and the writable `/usr/man` tree.
Programs can launch `/bin/sh` with `execve` or `execl`. Console and
Telnet logins start the resident shell.

```sh
make run-cf CF_NET=1 CF_RAM=4M DISK=build/cf-ash.img
```

Build and start the populated server image with the same shell and tools.

```sh
make cf-ash-server
make run-server DISK=build/cf-server-ash.img CF_RAM=4M
```

Use the split instruction and data build for scripts that need more
heap. It needs at least 1,920 KiB of extended memory. In QEMU it retained
480 shell variables in a test that exhausted the flat build's heap.
The same test took 18.54 seconds on a 6 MHz IBM AT over Telnet.
The split build also compresses long unexported variable values in memory
and streams them into expansions. It can join simple variable references
and literal text in a long assignment using several small heap blocks.
Assignments can share compressed values, including after the original
variable is overwritten or unset.
In QEMU, sharing reduced live heap allocations from 54,530 to 42,562
bytes at the same point in a GNU Autoconf 2.73 script. The script then
reached its compiler search. It still needs a compiler that Ash can
launch as a standalone program to generate a Makefile.

```sh
make cf-ash-split
make run-cf CF_NET=1 CF_RAM=4M DISK=build/cf-ash-split.img
make test-ia16-ash-split
```

`make ia16-ash-split` builds just the executable at
`build/ia16-ash-split/ash`. It runs on the split FreeDOS server and
the raw CF install image.

Copyright 1989 by Kenneth Almquist. The source distribution includes
the upstream Ash General Public License and Berkeley notices.
[ELKS source](https://github.com/ghaerr/elks/tree/v0.9.2/elkscmd/ash)
