#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define ATINFO_SPOOL 0xffff

int main(int argc, char **argv)
{
    char message[192];
    char *usage = "usage: atinfo [-g]\n";
    int record, length, slots;

    if (argc != 1) {
        if ((argc != 2 && argc != 4) || strcmp(argv[1], "-g")) {
            write(2, usage, strlen(usage));
            return 2;
        }
        if (puts("Content-Type: text/plain\r\n")) return 1;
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
