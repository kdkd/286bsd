#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int badresp(void)
{
    write(2,"fetch: invalid or incomplete HTTP response\r\n",44);
    return 1;
}

int ioerror(void)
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

static char *skip_ows(char *text)
{
    while (*text == ' ' || *text == '\t') text++;
    return text;
}

/* Parse a 32-bit length in two words using base-256 arithmetic. */
static int content_length(char *text, int *low, int *high, char *digits)
{
    unsigned char byte[4] = {0, 0, 0, 0};
    int carry, part;

    text=skip_ows(text);
    while (*text == '0' && isdigit(text[1])) text++;
    if (!isdigit(*text)) return 1;
    do {
        carry = *text - '0';
        for (part = 0; part < 4; part++) {
            carry += byte[part] * 10;
            byte[part] = carry;
            carry = carry >> 8;
        }
        if (carry) return 1;
        *digits++ = *text++;
    } while (isdigit(*text));
    memcpy(low, byte, 2);
    memcpy(high, byte+2, 2);
    *digits = 0;
    text=skip_ows(text);
    return *text != 0;
}

/* Native exec accepts at most 160 bytes across the argument strings. */
static char redirected[160];

/* Merge a Location reference with the URL of the current request. */
static int redirect_url(char *url, char *location)
{
    char *p = strchr(location, '#');
    char *path, *end;
    int prefix, length;

    if (p) *p=0;
    p=location;
    while (*p && *p!='/' && *p!='?' && *p!=':') p++;
    if (*p==':') prefix=0;
    else if (location[0]=='/' && location[1]=='/') prefix=5;
    else {
        path=strchr(url+7,'/');
        if (!path) return 1;
        if (!*location) end=url+strlen(url);
        else if (*location=='/') end=path;
        else {
            end=strchr(path,'?');
            if (end) *end=0;
            if (*location!='?') end=strrchr(path,'/')+1;
            else if (!end) end=path+strlen(path);
        }
        prefix=end-url;
    }
    length=strlen(location);
    if (prefix+length>=sizeof redirected) return 1;
    memcpy(redirected,url,prefix);
    memcpy(redirected+prefix,location,length+1);
    return 0;
}

enum { BODY_CLOSE, BODY_LENGTH, BODY_CHUNK, BODY_EMPTY };
enum {
    RESP_LOCATION = -2, RESP_REDIRECT, RESP_STATUS,
    RESP_HEADERS, RESP_READY, RESP_INFO
};

int main(int argc, char **argv)
{
    char digits[16];
    char buf[256];
    char head[384];
    char *arguments[5];
    int arg, fd, at, j, n, value, body=BODY_CLOSE, out, low=0, high=0, mode, http11=0;
    char *url, *destination, *field;

    if (argc!=5) return ioerror();
    fd=argv[4][0]-'0';
    if (fd<3 || fd>9) return ioerror();
    url=argv[1];
    mode=argv[2][0];
    destination=argv[3];
    if (!strcmp(destination,"-")) destination=0;

    out=destination ? -1 : 1;
    at=0;
    arg=RESP_STATUS;
    /* Read through the headers without taking body bytes from the next worker. */
    while (arg!=RESP_READY) {
        n=read(fd,buf,1);
        if (n<=0) return n<0 ? ioerror() : badresp();
        value=buf[0];
        if (value==10) {
            if (!at || head[at-1]!=13) return badresp();
            head[at-1]=0;
            if (arg==RESP_STATUS) {
                if (at<13 || strncmp(head,"http/1.",7) || head[8]!=' ' ||
                    !isdigit(head[7]) || head[12]>' ')
                    return badresp();
                http11=head[7]!='0';
                value=atoi(&head[9]);
                if (value<100 || value>599) return badresp();
                if (value<200 && value!=101) arg=RESP_INFO;
                else if (value==200 || value==204) {
                    arg=RESP_HEADERS;
                    if (value==204) body=BODY_EMPTY;
                }
                /* Bits for 301, 302, 303, 307 and 308. */
                else if (value>=301 && value<=308 && ((0xc7 >> (value-301)) & 1))
                    arg=RESP_REDIRECT;
                else {
                    fprintf(stderr,"fetch: HTTP status %d\r\n",value);
                    return 1;
                }
            } else if (at==1) {
                if (arg<0) {
                    if (arg==RESP_REDIRECT || mode<'2') return badresp();
                    close(fd);
                    digits[0]=mode-2;
                    digits[1]=0;
                    arguments[0]="fetch-redirect";
                    arguments[1]=redirected;
                    arguments[2]=digits;
                    arguments[3]=argv[3];
                    arguments[4]=0;
                    execv("/spool/bin/fetch",arguments);
                    execv("/usr/local/bin/fetch",arguments);
                    return ioerror();
                }
                arg=arg==RESP_INFO ? RESP_STATUS : RESP_READY;
            } else if (arg==RESP_INFO || body==BODY_EMPTY) {
                /* Informational and 204 responses end at the blank line. */
            } else if (arg<0) {
                if (!strncmp(head,"location:",9)) {
                    if (arg==RESP_LOCATION) return badresp();
                    j=skip_ows(head+9)-head;
                    while (j<at-1 && head[at-2]<=' ') head[--at-1]=0;
                    if (redirect_url(url,head+j)) return badresp();
                    arg=RESP_LOCATION;
                }
            } else if (!strncmp(head,"transfer-encoding:",18)) {
                field=skip_ows(head+18);
                if (!http11 || body || strncmp(field,"chunked",7)) return badresp();
                field=skip_ows(field+7);
                if (*field) return badresp();
                body=BODY_CHUNK;
            } else if (!strncmp(head,"content-length:",15)) {
                if (body || content_length(&head[15],&low,&high,digits)) return badresp();
                body=BODY_LENGTH;
            }
            at=0;
        } else {
            if (at==383 || !value) return badresp();
            if (arg>=0 || at<9) value=tolower(value);
            head[at]=value;
            at++;
        }
    }

    if (mode&1) {
        if (body!=BODY_LENGTH) return badresp();
        return puts(digits)!=0;
    }
    if (body==BODY_CHUNK) {
        arguments[0]="fetch-data";
        arguments[1]=argv[3];
        arguments[2]=argv[4];
        arguments[3]=0;
        execv("/spool/bin/fetch-data",arguments);
        execv("/usr/local/bin/fetch-data",arguments);
        return ioerror();
    }
    if (out<0) {
        out=open_output(head,destination);
        if (out<0) return output_error(destination);
    }
    while (!body || (low | high)) {
        j=sizeof buf;
        if (body && !high && low>=0 && low<j) j=low;
        n=read(fd,buf,j);
        if (n<=0) break;
        if (send_all(out,buf,n)) {
            n=-1;
            break;
        }
        if (body) {
            if (low>=0 && low<n) high--;
            low-=n;
        }
    }
    value=0;
    if (n<0) value=ioerror();
    else if (low | high) value=badresp();
    if (out<=1) return value;
    n=close(out);
    if (!value) {
        if (!n && !rename(head,destination)) return 0;
        value=output_error(destination);
    }
    unlink(head);
    return value;
}
