#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define BLOCK_BYTES 128

static int input[2];
static int block_start[2];
static int block_size[2];
static unsigned char blocks[2 * BLOCK_BYTES];
static int output_error;

/* Keep offsets in one word, with a separate high word when seeking. */
static int seek_input(int fd, int whence, int *position)
{
#ifdef __286BSD__
    int offset[2];

    offset[0] = *position;
    offset[1] = 0;
    if (lseek32(fd, offset, whence) || offset[1]) return 1;
    *position = offset[0];
#else
    off_t offset = lseek(fd, *position, whence);

    if (offset < 0 || offset > 65535) return 1;
    *position = offset;
#endif
    return 0;
}

/* Cache one block per file. */
static int byte_at(int side, int pos)
{
    int base = pos & ~(BLOCK_BYTES - 1);
    int offset = pos - base;
    unsigned char *block = &blocks[side * BLOCK_BYTES];
    int used = 0, got;

    if (block_start[side] != base) {
        if (seek_input(input[side], SEEK_SET, &base)) return -1;
        while (used < BLOCK_BYTES) {
            got = read(input[side], &block[used], BLOCK_BYTES - used);
            if (got < 0) return -1;
            if (!got) break;
            used += got;
        }
        block_start[side] = base;
        block_size[side] = used;
    }
    if (offset >= block_size[side]) return -1;
    return block[offset];
}

/* Return the common byte, -1 for different bytes, or -2 on a read error. */
static int common_byte(int oldpos, int newpos)
{
    int old = byte_at(0, oldpos), new = byte_at(1, newpos);

    if ((old | new) < 0) return -2;
    return old == new ? old : -1;
}

static void output(char *s, int length)
{
    if (!output_error && (int)fwrite(s, 1, length, stdout) != length) output_error = 1;
}

static void text(char *s)
{
    if (!output_error && fputs(s, stdout) < 0) output_error = 1;
}

void number(int n)
{
    if (!output_error && printf("%u", n) < 0) output_error = 1;
}

void range(int first, int count, int unified)
{
    number(count ? first : first-1);
    if (count==1 || (!count && !unified)) return;
    text(",");
    number(unified ? count : first+count-1);
}

void emit(int side, int start, int end, char *tag)
{
    /* A two-byte prefix can cross the flush boundary. */
    char tagged[BLOCK_BYTES + 2], *out = tagged;
    int last = '\n';

    if (output_error || start == end) return;
    while (start != end) {
        if (last == '\n') {
            *out++ = tag[0];
            if (tag[1]) *out++ = tag[1];
        }
        last = byte_at(side, start++);
        if (last < 0) {
            output_error = 1;
            return;
        }
        *out++ = last;
        if (out >= tagged + BLOCK_BYTES) {
            output(tagged, out - tagged);
            if (output_error) return;
            out = tagged;
        }
    }
    output(tagged, out - tagged);
    if (last != '\n') text("\n\\ No newline at end of file\n");
}

int context_before(int start, int count)
{
    int byte;

    while (count && start) {
        start--;
        if (!start) break;
        byte=byte_at(0,start-1);
        if (byte<0) return -1;
        if (byte==10) count--;
    }
    return start;
}

int context_after(int start, int remain, int limit, int *lines, int *position)
{
    int at=0, count=0, last=10;

    while (at != remain && count<limit) {
        last=byte_at(0,start+at);
        if (last<0) return -1;
        if (last==10) count++;
        at++;
    }
    *lines=count+(last!=10);
    *position = start + at;
    return 0;
}

int ioerror(void)
{
    fputs("diff: file or output error\r\n", stderr);
    return 2;
}

static int context_count(char *argument)
{
    int count = 0;
    unsigned char digit;

    do {
        digit = *argument++ - '0';
        if (digit > 9 || count > 999) return -1;
        count = count * 10 + digit;
    } while (*argument);
    return count;
}

int main(int argc, char **argv)
{
    int size[2];
    int lines[3];
    int side, i, j, prefix=0, start=0, suffix=0, binary=0, last, value;
    int unified=0, brief=0, before, first, context=3;
    char *oldpath, *newpath;

#ifndef __286BSD__
    setvbuf(stdout, 0, _IONBF, 0);
#endif
    oldpath=argc>1 ? argv[1] : "";
    first=*oldpath=='-' ? oldpath[1] : 0;
    brief=first=='q' && !oldpath[2];
    unified=first=='u' && !oldpath[2];
    side=1+brief+unified;
    if (first=='U') {
        unified=1;
        side=2;
        oldpath+=2;
        if (!*oldpath && argc>2) oldpath=argv[side++];
        context=context_count(oldpath);
    }
    if (argc!=side+2 || context<0) {
        fputs("usage: diff [-q|-u|-U LINES] OLD NEW\r\n", stderr);
        return 2;
    }
    oldpath=argv[argc-2];
    newpath=argv[argc-1];
    input[0]=open(oldpath,O_RDONLY);
    input[1]=open(newpath,O_RDONLY);
    for (side=0; side<2; side++) {
        if (input[side]<0) return ioerror();
        size[side]=0;
        if (seek_input(input[side], SEEK_END, &size[side])) return ioerror();
        block_start[side]=-1;
    }

    for (i=0; i!=size[0] && i!=size[1]; i++) {
        value=common_byte(i,i);
        if (value==-2) return ioerror();
        if (value<0) break;
        if (!value) binary=1;
        if (value==10) {
            prefix++;
            start=i+1;
        }
    }
    if (i==size[0] && i==size[1]) return 0;
    if (brief) {
        return printf("Files %s and %s differ\n", oldpath, newpath) < 0 ? ioerror() : 1;
    }

    for (i=0; i!=size[0]-start && i!=size[1]-start; i++) {
        value=common_byte(size[0]-1-i,size[1]-1-i);
        if (value==-2) return ioerror();
        if (value<0) break;
        if (!value) binary=1;
        if (value==10) suffix=i;
    }
    if (i && (i==size[0]-start || i==size[1]-start)) {
        side=0;
        if (i==size[0]-start) side=1;
        j=size[side]-1-i;
        value=byte_at(side,j);
        if (value<0) return ioerror();
        if (value==10) suffix=i;
    }
    for (side=0; side<2; side++) {
        first=size[side]-suffix;
        size[side]=first;
        before=0;
        last=10;
        for (i=start; i!=first; i++) {
            last=byte_at(side,i);
            if (last<0) return ioerror();
            if (!last) binary=1;
            if (last==10) before++;
        }
        lines[side]=before+(last!=10);
    }
    if (binary) {
        text("Binary files differ\n");
        return output_error ? ioerror() : 1;
    }

    if (unified) {
        before=(prefix<0 || prefix>context) ? context : prefix;
        value=context_before(start,before);
        if (value==-1 ||
            context_after(size[0],suffix,context,&lines[2],&last)) return ioerror();
        first=prefix-before+1;
        if (printf("--- %s\n+++ %s\n@@ -", oldpath, newpath) < 0) return ioerror();
        before+=lines[2];
        range(first,lines[0]+before,1);
        text(" +");
        range(first,lines[1]+before,1);
        text(" @@\n");
        emit(0,value,start," ");
    } else {
        range(prefix+1,lines[0],0);
        text(lines[0] ? (lines[1] ? "c" : "d") : "a");
        range(prefix+1,lines[1],0);
        text("\n");
    }
    emit(0,start,size[0],unified ? "-" : "< ");
    if (!unified && lines[0] && lines[1]) text("---\n");
    emit(1,start,size[1],unified ? "+" : "> ");
    if (unified) emit(0,size[0],last," ");
    return output_error ? ioerror() : 1;
}
