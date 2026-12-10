#include <fcntl.h>
#include <string.h>
#include <unistd.h>

int number(int n)
{
    char digits[5];
    int at=5;

    while (1) {
        at=at-1;
        digits[at]='0'+n%10;
        n=n/10;
        if (!n) break;
    }
    return write(1,&digits[at],5-at)==5-at;
}

int range(int first, int count, int unified)
{
    if (!number(count ? first : first-1)) return 0;
    if (count==1 || (!count && !unified)) return 1;
    return write(1,",",1)==1 && number(unified ? count : first+count-1);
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
    return last==10 || write(1,"\n\\ No newline at end of file\n",29)==29;
}

int byte_at(int fd, int pos)
{
    char b[1];

    if (lseek(fd,pos,SEEK_SET)!=pos || read(fd,b,1)!=1) return -1;
    return b[0]&255;
}

int context_before(int fd, int start, int count)
{
    int byte;

    while (count && start) {
        start--;
        if (!start) break;
        byte=byte_at(fd,start-1);
        if (byte<0) return -1;
        if (byte==10) count--;
    }
    return start;
}

int context_after(int fd, int start, int remain, int *lines)
{
    char b[1];
    int at=0, last=10;

    *lines=0;
    if (!remain) return start;
    if (lseek(fd,start,SEEK_SET)!=start) return -1;
    while (at<remain && *lines<3) {
        if (read(fd,b,1)!=1) return -1;
        last=b[0];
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

int heading(char *marker, char *name)
{
    int len=strlen(name);
    return write(1,marker,4)==4 && write(1,name,len)==len && write(1,"\n",1)==1;
}

int main(int argc, char **argv)
{
    char b[2];
    int fd[2];
    int size[2];
    int lines[3];
    int side, i, j, prefix=0, start=0, suffix=0, binary=0, last, value;
    int unified=0, lo, hi, before, first;

    if (argc>1 && !strcmp(argv[1],"-u")) unified=1;
    if (argc!=3+unified) {
        write(2,"usage: diff [-u] OLD NEW\r\n",26);
        return 2;
    }
    for (side=0; side<2; side++) {
        fd[side]=open(argv[side+1+unified],O_RDONLY);
        if (fd[side]<3) return ioerror();
        size[side]=lseek(fd[side],0,SEEK_END);
        if (size[side]<0 || lseek(fd[side],0,SEEK_SET)) return ioerror();
    }

    for (i=0; i<size[0] && i<size[1]; i++) {
        if (read(fd[0],b,1)!=1 || read(fd[1],&b[1],1)!=1) return ioerror();
        if (b[0]!=b[1]) break;
        if (!b[0]) binary=1;
        if (b[0]==10) {
            prefix++;
            start=i+1;
        }
    }
    if (i==size[0] && i==size[1]) return 0;

    for (i=0; i<size[0]-start && i<size[1]-start; i++) {
        for (side=0; side<2; side++) {
            value=byte_at(fd[side],size[side]-1-i);
            if (value<0) return ioerror();
            b[side]=value;
        }
        if (b[0]!=b[1]) break;
        if (!b[0]) binary=1;
        if (b[0]==10) suffix=i;
    }
    if (i && (i==size[0]-start || i==size[1]-start)) {
        side=0;
        if (i==size[0]-start) side=1;
        j=size[side]-1-i;
        if (j<start) suffix=i;
        else {
            value=byte_at(fd[side],j);
            if (value<0) return ioerror();
            if (value==10) suffix=i;
        }
    }
    for (side=0; side<2; side++) {
        size[side]=size[side]-suffix;
        if (lseek(fd[side],start,SEEK_SET)!=start) return ioerror();
        lines[side]=0;
        last=10;
        for (i=start; i<size[side]; i++) {
            if (read(fd[side],b,1)!=1) return ioerror();
            last=b[0];
            if (!last) binary=1;
            if (last==10) lines[side]=lines[side]+1;
        }
        if (last!=10) lines[side]=lines[side]+1;
    }
    if (binary) {
        write(1,"Binary files differ\n",20);
        return 1;
    }

    if (unified) {
        before=prefix<3 ? prefix : 3;
        lo=context_before(fd[0],start,before);
        hi=context_after(fd[0],size[0],suffix,&lines[2]);
        if (lo<0 || hi<0) return ioerror();
        first=prefix-before+1;
        if (!heading("--- ",argv[2]) || !heading("+++ ",argv[3]) || write(1,"@@ -",4)!=4 ||
            !range(first,lines[0]+before+lines[2],1) || write(1," +",2)!=2 ||
            !range(first,lines[1]+before+lines[2],1) || write(1," @@\n",4)!=4 ||
            !emit(fd[0],lo,start," ") || !emit(fd[0],start,size[0],"-") ||
            !emit(fd[1],start,size[1],"+") || !emit(fd[0],size[0],hi," ")) return ioerror();
        return 1;
    }
    if (!range(prefix+1,lines[0],0)) return ioerror();
    b[0]='c';
    if (!lines[0]) b[0]='a';
    else if (!lines[1]) b[0]='d';
    if (write(1,b,1)!=1 || !range(prefix+1,lines[1],0) || write(1,"\n",1)!=1) return ioerror();
    if (!emit(fd[0],start,size[0],"< ") ||
        (lines[0] && lines[1] && write(1,"---\n",4)!=4) ||
        !emit(fd[1],start,size[1],"> ")) return ioerror();
    return 1;
}
