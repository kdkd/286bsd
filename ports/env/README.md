# FreeBSD 2.2.8 env on 286BSD

Build with GCC IA-16 and the matching split CF shell image.

```sh
make ia16-env
make cf-boot CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/env.img
node tools/cfspool.mjs put build/env.img env build/ia16-env/env
make run-cf CF_SPLIT_SHELL=1 DISK=build/env.img
```

The executable is `build/ia16-env/env`. The example image places it
at `/usr/env`. Use its full path to call it from the shell prompt.

```sh
/usr/env LC_ALL=C
/usr/env -i PATH=/usr TERM=vt100 env
/usr/env -i TERM=vt100
```

With a native executable, `env` passes the edited environment to the
program. With only assignments, it prints the resulting variables.
Both `-i` and the historical `-` start with an empty environment.
When invoking a program by name after `-i`, supply its search path
with `PATH=...`.

The port uses the FreeBSD 2.2.8 source in `vendor/freebsd-2.2.8`.
It ran with 639 KiB of conventional memory in QEMU and on the 6 MHz
IBM AT over Telnet.
This product includes software developed by the University of
California, Berkeley and its contributors.
