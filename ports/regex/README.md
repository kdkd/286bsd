# FreeBSD libc regular expressions

This port builds the FreeBSD 2.2.8 implementation of `regcomp`, `regexec`,
`regerror`, and `regfree`. It includes basic and extended expressions,
captures, backreferences, C-locale character classes and ranges, and
`REG_STARTEND` for matching a byte range that can contain NULs.

```sh
make ia16-regex
make test-ia16-regex
```

Add `build/ia16-regex/include` to the compiler's include path. Link
`build/ia16-regex/libregex.a` after the application objects and link the
compatibility layout's `ctype.c` and the protected-mode `libgcc`.
Generate the layout with extended text and an 8 KiB stack. The compiled
expression and match state use the worker heap. Expressions that exceed
the available memory or the parser and matcher depth limits return
`REG_ESPACE`.
[GCC IA-16 layout and linking](../../docs/ia16.md#use-larger-executable-and-data-areas)

On macOS, use the DOSBox-X wrapper for `IA16_CC` and `IA16_LD` and
an ELF-capable `IA16_AR` such as Homebrew LLVM's `llvm-ar`.
[Configure the DOSBox-X toolchain](../../docs/ia16.md#use-the-dos-toolchain-from-macos)

The original sources and manuals come from FreeBSD's `release/2.2.8`
source at commit `8eb115465a9db8d2a05eaf5244d6e5e8a54087c2`. The library
retains its original notices. The port uses 32-bit bitsets for the
small matcher, bounds allocation sizes for 16-bit offsets, and limits
working stack depth. This product includes software developed by the
University of California, Berkeley and its contributors.
[Original license](../../vendor/freebsd-2.2.8/lib/libc/regex/COPYRIGHT)
