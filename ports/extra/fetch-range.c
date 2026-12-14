#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int badresp(void)
{
    write(2,"fetch: invalid or incomplete HTTP response\r\n",44);
    return 1;
}

static int ioerror(void)
{
    write(2,"fetch: connection or output failed\r\n",36);
    return 1;
}

static int output_error(char *destination)
{
    fprintf(stderr, "fetch: cannot write output %s\r\n", destination);
    return 1;
}

static int send_all(int fd, char *data, int size)
{
    int sent;

    while (size > 0) {
        sent = write(fd, data, size);
        if (sent < 1) return 1;
        data += sent;
        size -= sent;
    }
    return 0;
}

/* Stage a named download in the destination directory for rename. */
static int open_output(char *temp, char *destination)
{
    char *slash = strrchr(destination, '/');
    int prefix = slash ? slash - destination + 1 : 0;
    if (prefix > 60) return -1;
    memcpy(temp, destination, prefix);
    strcpy(temp + prefix, ".f0");
    temp[prefix + 2] = 'a' + (getpid() & 15);
    if (!strcmp(temp, destination)) return -1;
    return open(temp, O_WRONLY | O_CREAT | O_EXCL, 0644);
}

/* The CF file size is an unsigned 16-bit quantity. */
static int decimal(char *text, int *value)
{
    int digits=0, total=0, digit;
    while (isdigit(text[digits])) {
        digit=text[digits++]-'0';
        if (total<0 || total>6553 || (total==6553 && digit>5)) return -1;
        total=total*10+digit;
    }
    *value=total;
    return digits ? digits : -1;
}

static char *skip_space(char *text)
{
    while (*text==' ' || *text=='\t') text++;
    return text;
}

static int range_length(char *line, int offset, int *length)
{
    int start, end, total, n;
    if (strncmp(line,"bytes ",6)) return 1;
    line+=6;
    n=decimal(line,&start);
    if (n<0 || start!=offset || line[n]!='-') return 1;
    line+=n+1;
    n=decimal(line,&end);
    if (n<0 || line[n]!='/') return 1;
    line+=n+1;
    n=decimal(line,&total);
    if (n<0 || line[n] || end+1!=total ||
        (start^0x8000)>=(total^0x8000)) return 1;
    *length=total-start;
    return 0;
}

static int header_line(int fd, char *buf)
{
    int n=0;
    for (;;) {
        if (read(fd,buf+n,1)!=1 || !buf[n]) return -1;
        if (buf[n]=='\n') {
            if (!n || buf[--n]!='\r') return -1;
            if (n && (buf[0]==' ' || buf[0]=='\t')) return -1;
            while (n && (buf[n-1]==' ' || buf[n-1]=='\t')) n--;
            buf[n]=0;
            return n;
        }
        buf[n]=tolower(buf[n]);
        if (++n>=384) return -1;
    }
}

/* Copy a bounded byte count while keeping the existing destination intact. */
static int copy_exact(int from, int to, char *buf, int left)
{
    int take, n;
    while (left) {
        take=left>=0 && left<512 ? left : 512;
        n=read(from,buf,take);
        if (n<=0) return n ? -2 : -1;
        if (send_all(to,buf,n)) return -2;
        left-=n;
    }
    return 0;
}

static int range_output(int fd, char *destination, char *request)
{
    char temp[64], buf[512];
    char *field;
    int offset, n, body=0, length=0, has_length=0, in, out, result, closed;

    n=decimal(request,&offset);
    if (n<0 || request[n] || !offset || !strcmp(destination,"-")) return badresp();
    while ((n=header_line(fd,buf))>0) {
        if (!strncmp(buf,"content-range:",14)) {
            if (body || range_length(skip_space(buf+14),offset,&body)) return badresp();
        } else if (!strncmp(buf,"content-length:",15)) {
            field=skip_space(buf+15);
            n=decimal(field,&length);
            if (has_length || n<0 || field[n]) return badresp();
            has_length=1;
        } else if (!strncmp(buf,"transfer-encoding:",18) ||
            (!strncmp(buf,"content-type:",13) && !strncmp(skip_space(buf+13),"multipart/byteranges",20)) ||
            (!strncmp(buf,"content-encoding:",17) && strcmp(skip_space(buf+17),"identity"))) {
            return badresp();
        }
    }
    if (n<0 || !body || (has_length && length!=body)) return badresp();
    in=open(destination,O_RDONLY);
    if (in<0) return ioerror();
    out=open_output(temp,destination);
    if (out<0) {
        close(in);
        return output_error(destination);
    }
    result=copy_exact(in,out,buf,offset);
    if (!result && read(in,buf,1)!=0) result=-2;
    close(in);
    if (!result) result=copy_exact(fd,out,buf,body);
    if (!result && !has_length && read(fd,buf,1)!=0) result=-1;
    closed=close(out);
    if (!result && !closed && !rename(temp,destination)) return 0;
    unlink(temp);
    if (result==-1) return badresp();
    if (result==-2) return ioerror();
    return output_error(destination);
}

int main(int argc, char **argv)
{
    int fd;

    if (argc!=4) return ioerror();
    fd=argv[2][0]-'0';
    if (fd<3 || fd>9) return ioerror();
    return range_output(fd,argv[1],argv[2]+1);
}
