/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2002 Tim J. Robbins.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK_PORTABLE 1
#define CHECK_STRICT 2
#define PATH_BYTES 64
#define NAME_BYTES 56
#define PORT_PATH_BYTES 256
#define PORT_NAME_BYTES 14

static int report(char *path, char *reason)
{
    fprintf(stderr, "pathchk: %s: %s\r\n", path, reason);
    return 1;
}

static int nondirectory(char *path)
{
#ifdef __286BSD__
    int info[3];

    return !stat(path, info) && (info[0] & S_IFMT) != S_IFDIR;
#else
    struct stat info;

    return !stat(path, &info) && !S_ISDIR(info.st_mode);
#endif
}

static int add_component(char *prefix, int used, char *name, int length)
{
    if (length == 1 && name[0] == '.') return used;
    if (length == 2 && name[0] == '.' && name[1] == '.') {
        while (used > 1 && prefix[used - 1] != '/') used--;
        if (used > 1) used--;
        prefix[used] = 0;
        return used;
    }
    if (used + length + (used > 1) >= PATH_BYTES) return -1;
    if (used > 1) prefix[used++] = '/';
    memcpy(prefix + used, name, length);
    used += length;
    prefix[used] = 0;
    return used;
}

static int check_path(char *path, int flags)
{
    char prefix[PATH_BYTES], *part, *end = path;
    char *portable = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-";
    int maxpath = PATH_BYTES, maxname = NAME_BYTES, used = 1, length;

    if ((flags & CHECK_STRICT) && !*path) return report(path, "empty pathname");
    if (flags & CHECK_PORTABLE) {
        maxpath = PORT_PATH_BYTES;
        maxname = PORT_NAME_BYTES;
    } else if (*path != '/') {
        if (!getcwd(prefix, sizeof(prefix))) return report(path, "cannot read current directory");
        used = strlen(prefix);
    } else {
        prefix[0] = '/';
        prefix[1] = 0;
    }
    if ((int)strlen(path) >= maxpath) return report(path, "pathname too long");

    while (*end) {
        while (*end == '/') end++;
        if (!*end) break;
        part = end;
        if (flags && *part == '-') return report(path, "component starts with '-'");
        while (*end && *end != '/') {
            if ((flags & CHECK_PORTABLE) && !strchr(portable, *end))
                return report(path, "non-portable character");
            end++;
        }
        length = end - part;
        if (length > maxname) return report(path, "component too long");
        if (!(flags & CHECK_PORTABLE)) {
            used = add_component(prefix, used, part, length);
            if (used < 0) return report(path, "pathname too long");
            if (*end && nondirectory(prefix)) return report(path, "component is not a directory");
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    int option, flags = 0, status = 0;

    while ((option = getopt(argc, argv, "pP")) != -1) {
        if (option == 'p') flags |= CHECK_PORTABLE;
        else if (option == 'P') flags |= CHECK_STRICT;
        else break;
    }
    if (option != -1 || optind == argc) {
        fputs("usage: pathchk [-Pp] pathname ...\r\n", stderr);
        return 1;
    }
    while (optind < argc) {
        status |= check_path(argv[optind], flags);
        optind++;
    }
    return status;
}
