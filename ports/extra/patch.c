#include <fcntl.h>
#include <string.h>
#include <unistd.h>

int fail(void)
{
    write(2,"patch: invalid delta, changed input, or I/O error\r\n",51);
    return 1;
}

int getbyte(int fd)
{
    char b[1];
    int n=read(fd,b,1);
    if (n==1) return b[0];
    if (!n) return -1;
    return -2;
}

int putbyte(int ch)
{
    char b[1];
    b[0]=ch;
    return write(1,b,1)!=1;
}

int hunkln(int oldfd, int delta)
{
    char marker[27];
    int ch, eol=1, i, prefix='<';
    if (oldfd<0) prefix='>';
    if (getbyte(delta)!=prefix || getbyte(delta)!=' ') return 1;
    while (1) {
        ch=getbyte(delta);
        if (ch<0) return 1;
        if (ch==10) break;
        if (oldfd<0) {
            if (putbyte(ch)) return 1;
        } else if (getbyte(oldfd)!=ch) return 1;
    }
    /* The marker follows the synthetic newline on an unterminated line. */
    ch=getbyte(delta);
    if (ch==92) {
        for (i=0; i<27; i++) {
            ch=getbyte(delta);
            if (ch<0) return 1;
            marker[i]=ch;
        }
        if (strncmp(marker," No newline at end of file\n",27)) return 1;
        eol=0;
    } else if (ch!=-1 && (ch<0 || lseek(delta,-1,SEEK_CUR)<0)) return 1;
    if (oldfd<0) {
        if (eol) return putbyte(10);
        return 2;
    }
    ch=getbyte(oldfd);
    if (eol) return ch!=10;
    return ch!=-1;
}

int main(int argc, char **argv)
{
    char head[48];
    char buf[128];
    int field[5];
    int oldfd, delta, before=0, after=0, i, at, ch, n;

    if (argc!=3) {
        write(2,"usage: patch OLD DELTA > NEW\r\n",30);
        return 2;
    }
    oldfd=open(argv[1],O_RDONLY);
    delta=open(argv[2],O_RDONLY);
    if (oldfd<3 || delta<3) return fail();
    while (1) {
        ch=getbyte(delta);
        if (ch==-1) break;
        i=0;
        while (ch!=10) {
            if (i==47 || ch<0) return fail();
            head[i]=ch;
            i++;
            ch=getbyte(delta);
        }
        head[i]=0;
        at=0;
        for (i=0; i<4; i++) {
            n=0;
            ch=head[at]-'0';
            if (ch<0 || ch>9) return fail();
            while (ch>=0 && ch<=9) {
                if (n>3276 || n==3276 && ch>7) return fail();
                n=n*10+ch;
                at++;
                ch=head[at]-'0';
            }
            field[i]=n;
            if (!(i&1)) {
                if (head[at]==',') {
                    at++;
                    continue;
                }
                i++;
                field[i]=n;
            }
            if (i==1) {
                ch=head[at];
                if (ch!='a' && ch!='c' && ch!='d') return fail();
                field[4]=ch;
                at++;
            }
        }
        if (head[at]==13) at++;
        if (head[at] || field[0]>field[1] || field[2]>field[3]) return fail();
        n=field[0];
        ch=field[2];
        if (field[4]!='a') n=n-1;
        else if (field[0]!=field[1]) return fail();
        if (field[4]!='d') ch=ch-1;
        else if (field[2]!=field[3]) return fail();
        if (n<before || ch<after || n-before!=ch-after) return fail();
        while (before<n) {
            ch=getbyte(oldfd);
            if (ch<0 || putbyte(ch)) return fail();
            if (ch==10) {
                before++;
                after++;
            }
        }
        while (before<field[1]) {
            if (hunkln(oldfd,delta)) return fail();
            before++;
        }
        if (field[4]=='c' && (getbyte(delta)!='-' || getbyte(delta)!='-' ||
            getbyte(delta)!='-' || getbyte(delta)!=10)) return fail();
        while (after<field[3]) {
            ch=hunkln(-1,delta);
            if (ch==1) return fail();
            after++;
            if (ch==2) {
                if (after!=field[3] || getbyte(delta)!=-1 || getbyte(oldfd)!=-1) return fail();
                return 0;
            }
        }
    }
    while (1) {
        n=read(oldfd,buf,128);
        if (n<0) return fail();
        if (!n) return 0;
        i=0;
        while (i<n) {
            ch=write(1,&buf[i],n-i);
            if (ch<1) return fail();
            i=i+ch;
        }
    }
}
