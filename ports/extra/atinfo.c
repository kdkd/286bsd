#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define ATINFO_SPOOL 0xffff

int main(int argc, char **argv)
{
    char message[192];
    int record, length, slots;

    if (argc != 1) {
        if ((argc != 2 && argc != 4) || strcmp(argv[1], "-g")) {
            fputs("usage: atinfo [-g]\n", stderr);
            return 2;
        }
        fputs("Content-Type: text/plain\n\n", stdout);
    }
    for (record = 0; ; record++) {
        length = atinfo(record, message, sizeof(message));
        if (length == 0) break;
        if (length < 0 || write(1, message, length) != length) return 1;
    }
    slots = atinfo(ATINFO_SPOOL, 0, 0);
    if (slots != -1) {
        printf("/spool: %u used, %u free slots\n", slots & 255, (slots >> 8) & 255);
    }
    return 0;
}
