#include <fcntl.h>
#include <string.h>
#include <unistd.h>

enum { OLD, DELTA, BUFFER = 96 };

/* Both input cursors and the output buffer fit in the native data area. */
static char input[2 * BUFFER];
static char output[BUFFER];
static int descriptors[2];
static int next[2], end[2], pending;

int fail(void)
{
    write(2,"patch: invalid delta, changed input, or I/O error\r\n",51);
    return 1;
}

int getbyte(int stream)
{
    char *buf = input + stream * BUFFER;
    int at = next[stream], n;

    if (at == end[stream]) {
        n = read(descriptors[stream], buf, BUFFER);
        if (n <= 0) return n ? -2 : -1;
        end[stream] = n;
        at = 0;
    }
    next[stream] = at + 1;
    return buf[at] & 255;
}

static int flush(void)
{
    int at = 0, n;

    while (at < pending) {
        n = write(1, output + at, pending - at);
        if (n < 1) return 1;
        at += n;
    }
    pending = 0;
    return 0;
}

int putbyte(int ch)
{
    output[pending++] = ch;
    return pending == BUFFER && flush();
}

int hunkln(int tag)
{
    char *marker;
    int ch, eol=1;
    int copy=tag!='-' && tag!='<', check=tag!='+' && tag!='>';

    if ((tag=='<' || tag=='>') && getbyte(DELTA)!=' ') return 1;
    while (1) {
        ch=getbyte(DELTA);
        if (ch<0) return 1;
        if (ch==10) break;
        if (check && getbyte(OLD)!=ch) return 1;
        if (copy && putbyte(ch)) return 1;
    }
    /* The marker follows the synthetic newline on an unterminated line. */
    ch=getbyte(DELTA);
    if (ch==92) {
        marker = " No newline at end of file\n";
        while (*marker) if (getbyte(DELTA) != *marker++) return 1;
        eol=0;
    } else if (ch >= 0) next[DELTA]--;
    else if (ch != -1) return 1;
    if (check) {
        ch=getbyte(OLD);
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

int filename(int mark)
{
    int ch;

    if (getbyte(DELTA)!=mark || getbyte(DELTA)!=mark || getbyte(DELTA)!=' ') return 1;
    do {
        ch=getbyte(DELTA);
    } while (ch>=0 && ch!=10);
    return ch!=10;
}

int main(int argc, char **argv)
{
    char head[48];
    int field[6];
    int before=0, after=0, i, at, ch, n, unified=0, tag;

    if (argc!=3) {
        write(2,"usage: patch OLD DELTA > NEW\r\n",30);
        return 2;
    }
    descriptors[OLD]=open(argv[1],O_RDONLY);
    descriptors[DELTA]=open(argv[2],O_RDONLY);
    if (descriptors[OLD]<3 || descriptors[DELTA]<3) return fail();
    while (1) {
        ch=getbyte(DELTA);
        if (ch==-1) break;
        if (ch=='-' && !unified && !before && !after) {
            if (filename('-') || getbyte(DELTA)!='+' || filename('+')) return fail();
            unified=1;
            continue;
        }
        i=0;
        while (ch!=10) {
            if (ch<0) return fail();
            if (i<47) head[i++]=ch;
            else if (!unified) return fail();
            ch=getbyte(DELTA);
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
            ch=getbyte(OLD);
            if (ch<0 || putbyte(ch)) return fail();
            if (ch==10) {
                before++;
                after++;
            }
        }
        while (before<field[1] || after<field[3]) {
            if (unified) {
                tag=getbyte(DELTA);
                if (tag!=' ' && tag!='-' && tag!='+') return fail();
            } else if (before<field[1]) {
                if (getbyte(DELTA)!='<') return fail();
                tag='<';
            } else {
                if (getbyte(DELTA)!='>') return fail();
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
            ch=hunkln(tag);
            if (ch==1) return fail();
            if (ch==2) {
                if (before!=field[1] || after!=field[3] || getbyte(DELTA)!=-1 ||
                    getbyte(OLD)!=-1 || flush()) return fail();
                return 0;
            }
            if (!unified && tag=='<' && before==field[1] && field[4]=='c' &&
                (getbyte(DELTA)!='-' || getbyte(DELTA)!='-' || getbyte(DELTA)!='-' ||
                 getbyte(DELTA)!=10)) return fail();
        }
    }
    while ((ch = getbyte(OLD)) >= 0) if (putbyte(ch)) return fail();
    if (ch != -1 || flush()) return fail();
    return 0;
}
