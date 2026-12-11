#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

enum { IN_FULL, IN_PART, OUT_FULL, OUT_PART, BYTES };
enum { CONV_NOTRUNC = 1, CONV_SYNC = 2 };
static unsigned char totals[20];
static int quiet, block, count, skip, seek, conv;

int usage(void)
{
    char *text = "usage: dd [if=FILE] [of=FILE] [bs=BYTES] [count=BLOCKS] [skip=BLOCKS] [seek=BLOCKS] [conv=notrunc,sync] [status=none]\r\n";
    write(2, text, strlen(text));
    return 2;
}

int ioerror(void)
{
    write(2, "dd: input or output error\r\n", 27);
    return 1;
}

/* Keep 32-bit totals in byte limbs so conversion uses 16-bit division. */
static void add_total(int total, int add)
{
    unsigned char *bytes = totals + total * 4;
    int i;

    for (i = 0; i < 4 && add; i++) {
        add += bytes[i];
        bytes[i] = add & 255;
        add = add >> 8;
    }
}

static void print_total(int total)
{
    char digits[10];
    unsigned char bytes[4];
    int i, used = 10, remainder, value, more;

    memcpy(bytes, totals + total * 4, 4);
    do {
        remainder = 0;
        more = 0;
        for (i = 3; i >= 0; i--) {
            value = remainder * 256 + bytes[i];
            bytes[i] = value / 10;
            more = more | bytes[i];
            remainder = value % 10;
        }
        digits[--used] = remainder + '0';
    } while (more);
    write(2, digits + used, 10 - used);
}

static void report(void)
{
    if (quiet) return;
    print_total(IN_FULL);
    write(2, "+", 1);
    print_total(IN_PART);
    write(2, " records in\r\n", 13);
    print_total(OUT_FULL);
    write(2, "+", 1);
    print_total(OUT_PART);
    write(2, " records out\r\n", 14);
    print_total(BYTES);
    write(2, " bytes transferred\r\n", 20);
}

static int read_block(int fd, char *buf, int size)
{
    int used = 0, count;

    while (used < size) {
        count = read(fd, &buf[used], size - used);
        if (count < 0) return -1;
        if (!count) break;
        used = used + count;
    }
    return used;
}

static int seek_blocks(int fd, int size, int count)
{
    int offset[2];
    int bit, low, high;

    /* Multiply the block count by its size without a 32-bit C type. */
    offset[0] = 0;
    offset[1] = 0;
    for (bit = 16384; bit; bit = bit >> 1) {
        low = (offset[0] & 255) << 1;
        if (count & bit) low = low + size;
        high = ((offset[0] >> 8) & 255) * 2 + (low >> 8);
        offset[1] = (offset[1] << 1) + (high >> 8);
        offset[0] = (high << 8) | (low & 255);
    }
    return lseek32(fd, offset, SEEK_CUR);
}

static int skip_blocks(int fd, char *buf, int size, int count)
{
    int used;

    if (!seek_blocks(fd, size, count)) return 0;
    while (count--) {
        used = read_block(fd, buf, size);
        if (used <= 0) return used < 0;
    }
    return 0;
}

static int truncate_here(int fd)
{
    int position[2];

    position[0] = 0;
    position[1] = 0;
    if (lseek32(fd, position, SEEK_CUR) || position[1] || position[0] < 0) return 1;
    return ftruncate(fd, position[0]);
}

static int conversions(char *word)
{
    int flags = 0;

    for (;;) {
        if (!strncmp(word, "notrunc", 7)) {
            flags |= CONV_NOTRUNC;
            word += 7;
        } else if (!strncmp(word, "sync", 4)) {
            flags |= CONV_SYNC;
            word += 4;
        } else return -1;
        if (!*word) return flags;
        if (*word++ != ',') return -1;
    }
}

int main(int argc, char **argv)
{
    char small[512], *arg, *buf, *in=0, *out=0;
    int i, kind, n, digit, from=0, to=1, used;

    block=512;
    count=-1;
    seek=-1;
    for (i=1; i<argc; i++) {
        arg = argv[i];
        if (!strncmp(arg, "if=", 3)) in=arg+3;
        else if (!strncmp(arg, "of=", 3)) out=arg+3;
        else if (!strncmp(arg, "conv=", 5)) {
            n = conversions(arg + 5);
            if (n < 0) return usage();
            conv |= n;
        } else if (!strcmp(arg, "status=none")) quiet=1;
        else {
            kind = *arg;
            if (!strncmp(arg, "bs=", 3)) arg += 3;
            else if (!strncmp(arg, "count=", 6)) arg += 6;
            else if (!strncmp(arg, "skip=", 5)) {
                arg += 5;
                kind = 'k';
            } else if (!strncmp(arg, "seek=", 5)) arg += 5;
            else return usage();
            if (!*arg) return usage();
            n=0;
            while (*arg >= '0' && *arg <= '9') {
                digit = *arg++ - '0';
                if (n>3276 || n==3276 && digit>7) return usage();
                n=n*10+digit;
            }
            if (*arg) {
                if (kind != 'b' || strcmp(arg, "k") || n > 16) return usage();
                n *= 1024;
            }
            if (kind=='b') block=n;
            else if (kind=='k') skip=n;
            else if (kind=='s') seek=n;
            else count=n;
        }
    }
    if (block<1 || block>16384) return usage();
    if (in && !strcmp(in,"-")) in=0;
    if (out && !strcmp(out,"-")) out=0;
    if (in && out && !strcmp(in,out)) return usage();
    buf = small;
    if (block > 512) {
        buf = malloc(block);
        if (!buf) {
            write(2, "dd: insufficient memory\r\n", 25);
            return 1;
        }
    }
    if (in) {
        from=open(in,O_RDONLY);
        if (from<0) return ioerror();
    }
    if (skip && skip_blocks(from, buf, block, skip)) return ioerror();
    if (out) {
        n=O_WRONLY|O_CREAT;
        if (!(conv & CONV_NOTRUNC) && seek<0) n=n|O_TRUNC;
        to=open(out,n);
        if (to<0) return ioerror();
    }
    if (seek>=0) {
        if (seek_blocks(to,block,seek)) return ioerror();
        if (out && !(conv & CONV_NOTRUNC) && truncate_here(to)) return ioerror();
    }

    while (count!=0) {
        used=read_block(from,buf,block);
        if (used<0) {
            report();
            return ioerror();
        }
        if (!used) break;
        add_total(used == block ? IN_FULL : IN_PART, 1);
        if ((conv & CONV_SYNC) && used < block) {
            memset(&buf[used], 0, block - used);
            used = block;
        }
        i=0;
        while (i<used) {
            n=write(to,&buf[i],used-i);
            if (n<1) {
                report();
                return ioerror();
            }
            i=i+n;
            add_total(BYTES, n);
        }
        add_total(used == block ? OUT_FULL : OUT_PART, 1);
        if (count>0) count--;
    }
    if (from>2) close(from);
    if (to>2) close(to);
    report();
    return 0;
}
