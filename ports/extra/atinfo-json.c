#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define ATINFO_SPOOL 0xffff
#define ATINFO_MEMORY 0xfffd

static int emit(char *text, int length)
{
    return write(1, text, length) != length;
}

static int json_record(char *message, int length)
{
    char escape[6], *hex = "0123456789abcdef";
    int i, start = 0, byte, size;

    if (emit("\"", 1)) return 1;
    escape[0] = '\\';
    for (i = 0; i < length; i++) {
        byte = message[i] & 255;
        if (byte == '"' || byte == '\\') {
            escape[1] = byte;
            size = 2;
        } else if (byte < 32 || byte > 126) {
            escape[1] = 'u';
            escape[2] = '0';
            escape[3] = '0';
            escape[4] = hex[byte >> 4];
            escape[5] = hex[byte & 15];
            size = 6;
        } else continue;
        if (emit(message + start, i - start) || emit(escape, size)) return 1;
        start = i + 1;
    }
    return emit(message + start, length - start) || emit("\"", 1);
}

static int json_resources(int slots, int *memory, int length)
{
    if (fputs("],\"spool\":", stdout)) return 1;
    if (slots == -1) {
        if (fputs("null", stdout)) return 1;
    } else if (printf("{\"usedSlots\":%u,\"freeSlots\":%u}", slots & 255, (slots >> 8) & 255) < 0) return 1;
    if (fputs(",\"memoryKiB\":", stdout)) return 1;
    if (length == 12) {
        if (printf("{\"total\":%u,\"resident\":%u,\"free\":%u,\"kernel\":%u,\"reserved\":%u,\"unmanaged\":%u}",
            memory[0], memory[1], memory[2], memory[3], memory[4], memory[5]) < 0) return 1;
    } else if (fputs("null", stdout)) return 1;
    return puts("}");
}

int main(int argc, char **argv)
{
    char message[192];
    int memory[6];
    int record, length, slots, start, i, bytes, printed = 0;

    if (argc != 1) {
        if ((argc != 2 && argc != 4) || strcmp(argv[1], "-g")) {
            fputs("usage: atinfo-json [-g]\n", stderr);
            return 2;
        }
        if (puts("Content-Type: application/json\r\n")) return 1;
    }
    if (fputs("{\"hardware\":[", stdout)) return 1;
    for (record = 0; ; record++) {
        length = atinfo(record, message, sizeof(message));
        if (length == 0) break;
        if (length < 0) return 1;
        start = 0;
        for (i = 0; i <= length; i++) {
            if (i != length && message[i] != '\n') continue;
            bytes = i - start;
            if (bytes && message[i - 1] == '\r') bytes--;
            if (bytes) {
                if (printed && emit(",", 1)) return 1;
                if (json_record(message + start, bytes)) return 1;
                printed = 1;
            }
            start = i + 1;
        }
    }
    slots = atinfo(ATINFO_SPOOL, 0, 0);
    length = atinfo(ATINFO_MEMORY, memory, sizeof(memory));
    return json_resources(slots, memory, length);
}
