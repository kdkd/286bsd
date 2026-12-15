# FreeBSD pathchk on 286BSD

The CF release includes a native build of `pathchk`. The instructions
below build the FreeBSD source with GCC IA-16.

Build `pathchk` with GCC IA-16 and run it on a split CF system with at
least 4 MiB of RAM. The checker reports paths that exceed the target's
limits. Use `-p` to check portable names and `-P` to reject empty names
and components that start with a hyphen.

```sh
make ia16-pathchk
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/pathchk.img
node tools/cfspool.mjs put build/pathchk.img pathchk build/ia16-pathchk/pathchk
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=8M DISK=build/pathchk.img
```

Inside 286BSD, try `/usr/pathchk -p reports/today` and
`/usr/pathchk -P ./-draft`. A valid name returns status 0 with no output.
The port checks directory types explicitly because the 286BSD `stat`
wrapper reports pathname lookup failures as `ENOENT`.

The source and manual are from FreeBSD src commit `45dbec2695a9`.
[FreeBSD pathchk sources](https://cgit.freebsd.org/src/tree/usr.bin/pathchk?id=45dbec2695a97feccc5f8c7b1ee30d409185097e)
