# Almquist shell

This optional port builds the BSD-derived Almquist shell from ELKS 0.9.2
for split-shell CF images with extended memory. The source retains the
historical Bourne shell syntax, including shell functions, loops, pipes,
command substitution and here documents. The 286BSD port passes exported
variables to external programs through `execve`.

Build from the repository root using GCC IA-16 and NASM.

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

The interactive prompt supports echo and backspace. The port uses the
kernel's ten file descriptors and supports `command -v` and the exit
trap. Use the resident login shell for the commands built into 286BSD.
The kernel has no user signal handlers or terminal process groups.

Use `make cf-ash` to build `build/cf-ash.img` with an executable at
`/bin/sh` and the FreeBSD 2.2.8 `cat`, `env`, and `uname` in `/usr/bin`.
Programs can launch the shell with `execve` or `execl`. The image starts
the resident shell for console and Telnet logins. Run `man ash` for
the executable shell's command reference.

```sh
make run-cf CF_NET=1 CF_RAM=4M DISK=build/cf-ash.img
```

Copyright 1989 by Kenneth Almquist. The source distribution includes
the upstream Ash General Public License and Berkeley notices.
[ELKS source](https://github.com/ghaerr/elks/tree/v0.9.2/elkscmd/ash)
