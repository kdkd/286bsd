#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { BLOCK_BYTES = 128, LINE_BYTES = 256 };

static int descriptors[2], offset[2], remaining[2];
static char blocks[2 * BLOCK_BYTES];

int usage(void)
{
    fputs("usage: comm [-123i] LEFT RIGHT\n", stderr);
    return 2;
}

int failure(void)
{
    fputs("comm: I/O error or invalid line\n", stderr);
    return 2;
}

static int next_byte(int side)
{
    char *block = blocks + side * BLOCK_BYTES;
    int count;

    if (!remaining[side]) {
        count = read(descriptors[side], block, BLOCK_BYTES);
        if (count <= 0) return count < 0 ? -2 : -1;
        offset[side] = 0;
        remaining[side] = count;
    }
    remaining[side]--;
    return block[offset[side]++] & 255;
}

/* Return the length plus one, -1 at EOF, or -2 for an invalid line. */
static int next_line(int side, char *line)
{
    int ch, used = 0;

    while (used < LINE_BYTES) {
        ch = next_byte(side);
        if (ch == -2 || ch == 0) return -2;
        if (ch < 0 || ch == '\n') break;
        line[used++] = ch;
    }
    if (used == LINE_BYTES) {
        if (line[used - 1] != '\r' || next_byte(side) != '\n') return -2;
        used--;
    } else if (ch == '\n' && used && line[used - 1] == '\r') used--;
    line[used] = 0;
    if (ch < 0 && !used) return -1;
    return used + 1;
}

static int compare_folded(char *left, char *right)
{
    int diff;
    while (*left && *right) {
        diff = tolower(*left & 255) - tolower(*right & 255);
        if (diff) return diff;
        left++;
        right++;
    }
    return (*left & 255) - (*right & 255);
}

static int print_line(char *line, int length, int column, int mask)
{
    char row[LINE_BYTES + 2];
    int used = 0, sent = 0, count;

    while (column) {
        column--;
        if ((mask >> column) % 2 == 0) row[used++] = '\t';
    }
    memcpy(row + used, line, length);
    used += length;
    row[used++] = '\n';
    while (sent < used) {
        count = write(1, row + sent, used - sent);
        if (count <= 0) return 1;
        sent += count;
    }
    return 0;
}

int main(int argc, char **argv)
{
    char line[2 * LINE_BYTES];
    int left=0, right=0, base, i, n, mask=0;
    int arg, fold=0;

    for (arg=1;arg<argc;arg++) {
        if (argv[arg][0]!='-' || !argv[arg][1]) break;
        if (!strcmp(argv[arg], "--")) {
            arg++;
            break;
        }
        for (i=1;argv[arg][i];i++) {
            n=argv[arg][i];
            if (n=='i') fold=1;
            else if (n>='1' && n<='3') mask=mask|(1<<(n-'1'));
            else return usage();
        }
    }
    if (argc-arg!=2) return usage();
    if (strcmp(argv[arg], "-")) descriptors[0]=open(argv[arg], O_RDONLY);
    if (strcmp(argv[arg+1], "-")) descriptors[1]=open(argv[arg+1], O_RDONLY);
    if (descriptors[0]<0 || descriptors[1]<0) return failure();
    if (!descriptors[0] && !descriptors[1]) return usage();

    /* A side holds zero before reading, -1 at EOF, or its length plus one. */
    for (;;) {
        if (!left) left = next_line(0, line);
        if (!right) right = next_line(1, line + LINE_BYTES);
        if (left == -2 || right == -2) return failure();
        if (left<0 && right<0) return 0;
        if (left<0) n=1;
        else if (right<0) n=-1;
        else if (fold) n=compare_folded(line, line + LINE_BYTES);
        else n=strncmp(line, line + LINE_BYTES, LINE_BYTES);
        i=0;
        base=0;
        if (n<0) {
            n=left-1;
            left=0;
        } else if (n>0) {
            i=1;
            base=LINE_BYTES;
            n=right-1;
            right=0;
        } else {
            i=2;
            n=left-1;
            left=0;
            right=0;
        }
        if ((mask>>i)%2) continue;
        if (print_line(line + base, n, i, mask)) return failure();
    }
}
