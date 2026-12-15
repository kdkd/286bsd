# FreeBSD uname

Build the FreeBSD 2.2.8 `uname` with GCC IA-16 from the checkout root.

```sh
make ia16-uname
```

The executable is `build/ia16-uname/uname`. It uses 286BSD's `sysctl`
interface for the current hostname, release, version, and machine
type. The original BSD options include `-a`, `-m`, `-n`, `-p`, `-r`,
`-s`, and `-v`.

`make cf-ash` installs this executable at `/usr/bin/uname` so the
Almquist shell can launch it through `PATH`.
[Imported FreeBSD source](../../vendor/freebsd-2.2.8/usr.bin/uname/uname.c)
