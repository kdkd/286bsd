/* Copyright (c) 1980, 1988, 1993 The Regents of the University of California.
 * See from-notice.h for the redistribution terms. */
/* Adapted from the from command in FreeBSD 2.2.8. */
#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { BLOCK_BYTES = 128, ENVELOPE_BYTES = 512, MAIL_PATH_BYTES = 64 };

static int sender_matches(char *name, int length, char *sender)
{
    int start, end = 0, offset, wanted;

    if (!sender) return 1;
    while (end < length && !isspace(name[end] & 255)) end++;
    wanted = strlen(sender);
    for (start = 0; start + wanted <= end; start++) {
        for (offset = 0; offset < wanted; offset++) {
            if (tolower(name[start + offset] & 255) != tolower(sender[offset] & 255))
                break;
        }
        if (offset == wanted) return 1;
    }
    return 0;
}

static int emit(char *text, int length)
{
    int done = 0, count;

    while (done < length) {
        count = write(1, text + done, length - done);
        if (count <= 0) return 1;
        done += count;
    }
    return 0;
}

static int header(char *line, int length, int clipped, char *sender, int ended)
{
    if (length < 5 || strncmp(line, "From ", 5) ||
        !sender_matches(line + 5, length - 5, sender)) return 0;
    if (clipped || emit(line, length)) return 1;
    return ended && emit("\n", 1);
}

static int scan_mailbox(int fd, char *sender)
{
    char block[BLOCK_BYTES], line[ENVELOPE_BYTES];
    int count, index, ch, used = 0, blank = 1, clipped = 0;

    while ((count = read(fd, block, sizeof(block))) > 0) {
        for (index = 0; index < count; index++) {
            ch = block[index];
            if (ch == '\n') {
                if (blank && header(line, used, clipped, sender, 1)) return 1;
                blank = !used || (used == 1 && line[0] == '\r');
                used = clipped = 0;
            } else if (used < ENVELOPE_BYTES) line[used++] = ch;
            else clipped = 1;
        }
    }
    if (count < 0) return 1;
    return blank && header(line, used, clipped, sender, 0);
}

static char *mailbox_path(char *path, char *user)
{
    char *mail;

    if (!user) {
        mail = getenv("MAIL");
        if (mail && *mail) return mail;
        user = getenv("LOGNAME");
        if (!user || !*user) user = getenv("USER");
    }
    if (!user || !*user || strchr(user, '/') ||
        strlen(user) >= MAIL_PATH_BYTES - 10) return 0;
    strcpy(path, "/var/mail/");
    strcat(path, user);
    return path;
}

static int usage(void)
{
    fputs("usage: from [-f FILE] [-s SENDER] [USER]\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    char path[MAIL_PATH_BYTES], *file = 0, *sender = 0, *user = 0;
    int option, fd = 0, failed;

    while ((option = getopt(argc, argv, "f:s:")) != -1) {
        if (option == 'f') file = optarg;
        else if (option == 's') sender = optarg;
        else return usage();
    }
    if (optind < argc) {
        if (file || optind + 1 != argc) return usage();
        user = argv[optind];
    }
    if (!file) file = mailbox_path(path, user);
    if (!file) {
        fputs("from: cannot determine mailbox\n", stderr);
        return 1;
    }
    if (strcmp(file, "-")) fd = open(file, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "from: cannot read %s\n", file);
        return 1;
    }
    failed = scan_mailbox(fd, sender);
    if (fd && close(fd)) failed = 1;
    if (failed) fputs("from: mailbox input or output error\n", stderr);
    return failed;
}
