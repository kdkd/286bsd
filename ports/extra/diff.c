#include <fcntl.h>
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

int range(int first, int count)
{
    if (!count) return number(first-1);
    if (!number(first)) return 0;
    if (count==1) return 1;
    return write(1,",",1)==1 && number(first+count-1);
}

int ioerror(void)
{
    write(2,"diff: file or output error\r\n",28);
    return 2;
}

int main(int argc, char **argv)
{
    char b[2];
    int fd[2];
    int size[2];
    int lines[2];
    int side, i, j, prefix=0, start=0, suffix=0, binary=0, last;

    if (argc!=3) {
        write(2,"usage: diff OLD NEW\r\n",21);
        return 2;
    }
    for (side=0; side<2; side++) {
        fd[side]=open(argv[side+1],O_RDONLY);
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
            j=size[side]-1-i;
            if (lseek(fd[side],j,SEEK_SET)!=j || read(fd[side],&b[side],1)!=1) return ioerror();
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
            if (lseek(fd[side],j,SEEK_SET)!=j || read(fd[side],b,1)!=1) return ioerror();
            if (b[0]==10) suffix=i;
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

    if (!range(prefix+1,lines[0])) return ioerror();
    b[0]='c';
    if (!lines[0]) b[0]='a';
    else if (!lines[1]) b[0]='d';
    if (write(1,b,1)!=1 || !range(prefix+1,lines[1]) || write(1,"\n",1)!=1) return ioerror();
    for (side=0; side<2; side++) {
        if (start==size[side]) continue;
        if (side && lines[0] && write(1,"---\n",4)!=4) return ioerror();
        if (lseek(fd[side],start,SEEK_SET)!=start) return ioerror();
        last=10;
        for (i=start; i<size[side]; i++) {
            if (last==10) {
                if (!side && write(1,"< ",2)!=2) return ioerror();
                if (side && write(1,"> ",2)!=2) return ioerror();
            }
            if (read(fd[side],b,1)!=1 || write(1,b,1)!=1) return ioerror();
            last=b[0];
        }
        if (last!=10 && write(1,"\n\\ No newline at end of file\n",29)!=29) return ioerror();
    }
    return 1;
}
