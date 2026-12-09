#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char message[192];
    int record, length;

    if (argc != 1) {
        if (argc != 2 || strcmp(argv[1], "-g")) {
            fputs("usage: atinfo [-g]\n", stderr);
            return 2;
        }
        fputs("Content-Type: text/plain\n\n", stdout);
    }
    for (record = 0; ; record++) {
        length = bootlog(record, message, sizeof(message));
        if (length == 0) break;
        if (length < 0 || write(1, message, length) != length) return 1;
    }
    return 0;
}
