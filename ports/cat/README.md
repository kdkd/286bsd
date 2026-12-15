# FreeBSD cat

Build the FreeBSD 2.2.8 `cat` with GCC IA-16 from the checkout root.

```sh
make ia16-cat
```

The executable is `build/ia16-cat/cat`. It accepts the original
`-benstuv` options, file names, and `-` for standard input. The raw
copy uses a 512-byte buffer. Line numbers use 32 bits on the 286.
[Imported FreeBSD source](../../vendor/freebsd-2.2.8/bin/cat/cat.c)
