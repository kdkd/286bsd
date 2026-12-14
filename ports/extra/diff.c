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

/* Keep one block per file so scans can alternate between inputs. */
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

    if (old < 0 || new < 0) return -2;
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

/* Emit a group of complete lines or one final line without a newline. */
int emit(int side, int start, int end, char *tag)
{
    /* A two-byte prefix can cross the flush boundary. */
    char tagged[BLOCK_BYTES + 2], *out = tagged;
    int last = '\n';

    if (output_error) return 0;
    if (start == end) return 1;
    while (start != end) {
        if (last == '\n') {
            *out++ = tag[0];
            if (tag[1]) *out++ = tag[1];
        }
        last = byte_at(side, start++);
        if (last < 0) return 0;
        *out++ = last;
        if (out >= tagged + BLOCK_BYTES) {
            output(tagged, out - tagged);
            if (output_error) return 0;
            out = tagged;
        }
    }
    output(tagged, out - tagged);
    if (last != '\n') text("\n\\ No newline at end of file\n");
    return !output_error;
}

int context_before(int start, int count, int *position)
{
    int byte;

    while (count && start) {
        start--;
        if (!start) break;
        byte=byte_at(0,start-1);
        if (byte<0) return -1;
        if (byte==10) count--;
    }
    *position = start;
    return 0;
}

int context_after(int start, int remain, int *lines, int *position)
{
    int at=0, last=10;

    *lines=0;
    while (at != remain && *lines<3) {
        last=byte_at(0,start+at);
        if (last<0) return -1;
        if (last==10) *lines=*lines+1;
        at++;
    }
    if (last!=10) *lines=*lines+1;
    *position = start + at;
    return 0;
}

int ioerror(void)
{
    write(2,"diff: file or output error\r\n",28);
    return 2;
}

int main(int argc, char **argv)
{
    int size[2];
    int lines[3];
    int side, i, j, prefix=0, start=0, suffix=0, binary=0, last, value;
    int unified=0, brief=0, before, first;
    char *oldpath, *newpath;

#ifndef __286BSD__
    setvbuf(stdout, 0, _IONBF, 0);
#endif
    if (argc>1 && !strcmp(argv[1],"-u")) unified=1;
    else if (argc>1 && !strcmp(argv[1],"-q")) brief=1;
    if (argc!=3+(unified || brief)) {
        write(2,"usage: diff [-q|-u] OLD NEW\r\n",29);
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
        if (i==size[side]-start) suffix=i;
        else {
            value=byte_at(side,j);
            if (value<0) return ioerror();
            if (value==10) suffix=i;
        }
    }
    for (side=0; side<2; side++) {
        size[side]=size[side]-suffix;
        lines[side]=0;
        last=10;
        for (i=start; i!=size[side]; i++) {
            last=byte_at(side,i);
            if (last<0) return ioerror();
            if (!last) binary=1;
            if (last==10) lines[side]=lines[side]+1;
        }
        if (last!=10) lines[side]=lines[side]+1;
    }
    if (binary) {
        text("Binary files differ\n");
        return output_error ? ioerror() : 1;
    }

    if (unified) {
        before=(prefix & ~3) ? 3 : prefix;
        if (context_before(start,before,&value) ||
            context_after(size[0],suffix,&lines[2],&last)) return ioerror();
        first=prefix-before+1;
        if (printf("--- %s\n+++ %s\n@@ -", oldpath, newpath) < 0) return ioerror();
        range(first,lines[0]+before+lines[2],1);
        text(" +");
        range(first,lines[1]+before+lines[2],1);
        text(" @@\n");
        if (!emit(0,value,start," ") || !emit(0,start,size[0],"-") ||
            !emit(1,start,size[1],"+") || !emit(0,size[0],last," ")) return ioerror();
        return 1;
    }
    range(prefix+1,lines[0],0);
    text(lines[0] ? (lines[1] ? "c" : "d") : "a");
    range(prefix+1,lines[1],0);
    text("\n");
    if (!emit(0,start,size[0],"< ")) return ioerror();
    if (lines[0] && lines[1]) text("---\n");
    if (!emit(1,start,size[1],"> ")) return ioerror();
    return 1;
}
