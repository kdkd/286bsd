# pr on 286BSD

The FreeBSD 2.2.8 `pr` paginates text, numbers lines, and places columns
side by side. Use a split-shell CF image with at least 4 MiB of RAM and
build the port with GCC IA-16, NASM, and Node.

```sh
make ia16-pr
make cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK=build/pr.img
node tools/cfspool.mjs put build/pr.img pr build/ia16-pr/pr
make run-cf CF_NET=1 CF_SPLIT_SHELL=1 CF_RAM=4M DISK=build/pr.img
```

At the 286BSD prompt, try a page header or arrange account names in two
columns without headers.

```sh
/spool/pr -l 20 -h Accounts /etc/passwd
cut -d : -f 1 /etc/passwd | /spool/pr -t -2 -s:
```

The port takes header dates from the system clock and prints diagnostic
messages as they occur. It accepts up to 32 columns, 4,096 rows per page,
and 1,024 characters of page width. Vertical columns share a 28 KiB page
workspace. Reduce the page length or width if a layout exceeds it.
The default width with `-s` is 384.

The original program and manual are under
`vendor/freebsd-2.2.8/usr.bin/pr`. The port's `prepare` target stages the
sources and generates the layout for a DOS compiler build.
[FreeBSD 2.2.8 pr(1)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=pr&sektion=1)
