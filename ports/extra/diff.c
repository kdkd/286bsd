#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define BLOCK_BYTES 128

static int input[2];
static int block_start[2];
static int block_size[2];
static unsigned char blocks[2 * BLOCK_BYTES];
static int output_error;

/* Keep one block per file so scans can alternate between inputs. */
static int byte_at(int side, int pos)
{
    int base = pos & ~(BLOCK_BYTES - 1);
    int offset = pos - base;
    unsigned char *block = &blocks[side * BLOCK_BYTES];
    int used = 0, got;

    if (block_start[side] != base) {
        if (lseek(input[side], base, SEEK_SET) != base) return -1;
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

static void output(char *s, int length)
{
    if (!output_error && write(1, s, length) != length) output_error = 1;
}

static void text(char *s)
{
    output(s, strlen(s));
}

void number(int n)
{
    char digits[5];
    int at=5;

    while (1) {
        at=at-1;
        digits[at]='0'+n%10;
        n=n/10;
        if (!n) break;
    }
    output(&digits[at],5-at);
}

void range(int first, int count, int unified)
{
    number(count ? first : first-1);
    if (count==1 || (!count && !unified)) return;
    text(",");
    number(unified ? count : first+count-1);
}

/* Emit a group of complete lines or one final line without a newline. */
int emit(int fd, int start, int end, char *tag)
{
    char b[1];
    int last=10, width=strlen(tag);

    if (start==end) return 1;
    if (lseek(fd,start,SEEK_SET)!=start) return 0;
    while (start<end) {
        if (last==10 && write(1,tag,width)!=width) return 0;
        if (read(fd,b,1)!=1 || write(1,b,1)!=1) return 0;
        last=b[0];
        start++;
    }
    if (last!=10) text("\n\\ No newline at end of file\n");
    return !output_error;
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

int context_after(int start, int remain, int *lines)
{
    int at=0, last=10;

    *lines=0;
    while (at<remain && *lines<3) {
        last=byte_at(0,start+at);
        if (last<0) return -1;
        if (last==10) *lines=*lines+1;
        at++;
    }
    if (last!=10) *lines=*lines+1;
    return start+at;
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
        size[side]=lseek(input[side],0,SEEK_END);
        if (size[side]<0) return ioerror();
        block_start[side]=-1;
    }

    for (i=0; i<size[0] && i<size[1]; i++) {
        value=byte_at(0,i);
        last=byte_at(1,i);
        if (value<0 || last<0) return ioerror();
        if (value!=last) break;
        if (!value) binary=1;
        if (value==10) {
            prefix++;
            start=i+1;
        }
    }
    if (i==size[0] && i==size[1]) return 0;
    if (brief) {
        text("Files ");
        text(oldpath);
        text(" and ");
        text(newpath);
        text(" differ\n");
        return output_error ? ioerror() : 1;
    }

    for (i=0; i<size[0]-start && i<size[1]-start; i++) {
        value=byte_at(0,size[0]-1-i);
        last=byte_at(1,size[1]-1-i);
        if (value<0 || last<0) return ioerror();
        if (value!=last) break;
        if (!value) binary=1;
        if (value==10) suffix=i;
    }
    if (i && (i==size[0]-start || i==size[1]-start)) {
        side=0;
        if (i==size[0]-start) side=1;
        j=size[side]-1-i;
        if (j<start) suffix=i;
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
        for (i=start; i<size[side]; i++) {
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
        before=prefix<3 ? prefix : 3;
        value=context_before(start,before);
        last=context_after(size[0],suffix,&lines[2]);
        if (value<0 || last<0) return ioerror();
        first=prefix-before+1;
        text("--- ");
        text(oldpath);
        text("\n+++ ");
        text(newpath);
        text("\n@@ -");
        range(first,lines[0]+before+lines[2],1);
        text(" +");
        range(first,lines[1]+before+lines[2],1);
        text(" @@\n");
        if (output_error ||
            !emit(input[0],value,start," ") || !emit(input[0],start,size[0],"-") ||
            !emit(input[1],start,size[1],"+") || !emit(input[0],size[0],last," ")) return ioerror();
        return 1;
    }
    range(prefix+1,lines[0],0);
    if (!lines[0]) text("a");
    else if (!lines[1]) text("d");
    else text("c");
    range(prefix+1,lines[1],0);
    text("\n");
    if (output_error || !emit(input[0],start,size[0],"< ")) return ioerror();
    if (lines[0] && lines[1]) text("---\n");
    if (output_error || !emit(input[1],start,size[1],"> ")) return ioerror();
    return 1;
}
