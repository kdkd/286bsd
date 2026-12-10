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
    if (n==1) return b[0]&255;
    if (!n) return -1;
    return -2;
}

int putbyte(int ch)
{
    char b[1];
    b[0]=ch;
    return write(1,b,1)!=1;
}

int hunkln(int oldfd, int delta, int tag)
{
    char marker[27];
    int ch, eol=1, i;
    int copy=tag!='-' && tag!='<', check=tag!='+' && tag!='>';

    if ((tag=='<' || tag=='>') && getbyte(delta)!=' ') return 1;
    while (1) {
        ch=getbyte(delta);
        if (ch<0) return 1;
        if (ch==10) break;
        if (check && getbyte(oldfd)!=ch) return 1;
        if (copy && putbyte(ch)) return 1;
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
    if (check) {
        ch=getbyte(oldfd);
        if (ch!=(eol ? 10 : -1)) return 1;
    }
    if (!copy) return 0;
    if (!eol) return 2;
    return putbyte(10);
}

int number(char *head, int *at)
{
    int ch=head[*at]-'0', n=0;

    if (ch<0 || ch>9) return -1;
    while (ch>=0 && ch<=9) {
        if (n>3276 || (n==3276 && ch>7)) return -1;
        n=n*10+ch;
        *at=*at+1;
        ch=head[*at]-'0';
    }
    return n;
}

/* Normalize a unified span to counts before and after its lines. */
int span(char *head, int *at, int *range)
{
    int first=number(head,at), count=1;

    if (first<0) return 1;
    if (head[*at]==',') {
        *at=*at+1;
        count=number(head,at);
        if (count<0) return 1;
    }
    if (count && !first) return 1;
    if (count) first--;
    if (count>32767-first) return 1;
    range[0]=first;
    range[1]=first+count;
    return 0;
}

int filename(int delta, int mark)
{
    int ch;

    if (getbyte(delta)!=mark || getbyte(delta)!=mark || getbyte(delta)!=' ') return 1;
    do {
        ch=getbyte(delta);
    } while (ch>=0 && ch!=10);
    return ch!=10;
}

int main(int argc, char **argv)
{
    char head[48];
    char buf[128];
    int field[6];
    int oldfd, delta, before=0, after=0, i, at, ch, n, unified=0, tag;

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
        if (ch=='-' && !unified && !before && !after) {
            if (filename(delta,'-') || getbyte(delta)!='+' || filename(delta,'+')) return fail();
            unified=1;
            continue;
        }
        i=0;
        while (ch!=10) {
            if (ch<0) return fail();
            if (i<47) head[i++]=ch;
            else if (!unified) return fail();
            ch=getbyte(delta);
        }
        head[i]=0;
        field[5]=0;
        if (unified) {
            if (strncmp(head,"@@ -",4)) return fail();
            field[5]=4;
            if (span(head,&field[5],field)) return fail();
            at=field[5];
            if (strncmp(&head[at]," +",2)) return fail();
            field[5]=at+2;
            if (span(head,&field[5],&field[2])) return fail();
            at=field[5];
            if (strncmp(&head[at]," @@",3) || head[at+3]>32) return fail();
            n=field[0];
            ch=field[2];
        } else {
            for (i=0; i<4; i++) {
                n=number(head,&field[5]);
                if (n<0) return fail();
                at=field[5];
                field[i]=n;
                if (!(i&1)) {
                    if (head[at]==',') {
                        field[5]=at+1;
                        continue;
                    }
                    i++;
                    field[i]=n;
                }
                if (i==1) {
                    ch=head[at];
                    if (ch!='a' && ch!='c' && ch!='d') return fail();
                    field[4]=ch;
                    field[5]=at+1;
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
        }
        if (n<before || ch<after || n-before!=ch-after) return fail();
        while (before<n) {
            ch=getbyte(oldfd);
            if (ch<0 || putbyte(ch)) return fail();
            if (ch==10) {
                before++;
                after++;
            }
        }
        while (before<field[1] || after<field[3]) {
            if (unified) {
                tag=getbyte(delta);
                if (tag!=' ' && tag!='-' && tag!='+') return fail();
            } else if (before<field[1]) {
                if (getbyte(delta)!='<') return fail();
                tag='<';
            } else {
                if (getbyte(delta)!='>') return fail();
                tag='>';
            }
            if (tag!='+' && tag!='>') {
                if (before==field[1]) return fail();
                before++;
            }
            if (tag!='-' && tag!='<') {
                if (after==field[3]) return fail();
                after++;
            }
            ch=hunkln(oldfd,delta,tag);
            if (ch==1) return fail();
            if (ch==2) {
                if (before!=field[1] || after!=field[3] || getbyte(delta)!=-1 ||
                    getbyte(oldfd)!=-1) return fail();
                return 0;
            }
            if (!unified && tag=='<' && before==field[1] && field[4]=='c' &&
                (getbyte(delta)!='-' || getbyte(delta)!='-' || getbyte(delta)!='-' ||
                 getbyte(delta)!=10)) return fail();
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
