#include <ctype.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int usage(void)
{
    write(2, "usage: fetch [-s | -o FILE] http://HOST[:PORT][/PATH]\r\n", 55);
    return 2;
}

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
    int prefix = strlen(destination);

    while (prefix && destination[prefix - 1] != '/') prefix--;
    if (prefix > 60) return -1;
    memcpy(temp, destination, prefix);
    strcpy(temp + prefix, ".f0");
    temp[prefix + 2] = 'a' + (getpid() & 15);
    if (!strcmp(temp, destination)) return -1;
    return open(temp, O_WRONLY | O_CREAT | O_EXCL, 0644);
}

/* Parse a 32-bit length in two words using base-256 arithmetic. */
static int content_length(char *text, int *size, char *digits)
{
    int byte[4] = {0, 0, 0, 0};
    int carry, part;

    while (*text == ' ' || *text == 9) text++;
    while (*text == '0' && isdigit(text[1])) text++;
    if (!isdigit(*text)) return 1;
    do {
        carry = *text - '0';
        for (part = 0; part < 4; part++) {
            carry += byte[part] * 10;
            byte[part] = carry & 255;
            carry = carry >> 8;
        }
        if (carry) return 1;
        *digits++ = *text++;
    } while (isdigit(*text));
    size[0] = (byte[1] << 8) | byte[0];
    size[1] = (byte[3] << 8) | byte[2];
    *digits = 0;
    while (*text == ' ' || *text == 9) text++;
    return *text != 0;
}

/* Native exec accepts at most 160 bytes across the argument strings. */
static char redirected[160];

int main(int argc, char **argv)
{
    char addr[16] = "\020\002\000\120"; /* length, AF_INET, port 80 */
    char buf[256];
    char head[384];
    int left[2];
    int arg, authority, fd, at, i, j, n, value, sized=0, out, low=0, high=0, head_only;
    char *url, *destination;

    if (argc!=4) return usage();
    url=argv[1];
    head_only=argv[2][0]&1;
    destination=argv[3];
    if (!strcmp(destination,"-")) destination=0;

    out=destination ? -1 : 1;
    if (strncmp(url,"http://",7)) return usage();
    at=7;
    while ((value=url[at]) && value!=':' && value!='/') at++;
    if (at==7) return usage();
    memcpy(head,&url[7],at-7);
    head[at-7]=0;
    if (url[at]==':') {
        at++;
        value=0;
        while (isdigit(url[at])) {
            n=url[at++]-'0';
            if (value<0 || value>6553 || value==6553 && n>5) return usage();
            value=value*10+n;
        }
        if (!value) return usage();
        addr[2]=value>>8;
        addr[3]=value;
    }
    value=url[at];
    if (value && value!='/') return usage();
    if (resolve(head,&addr[4])) {
        write(2,"fetch: cannot resolve host\r\n",28);
        return 1;
    }

    j=at;
    while (value) {
        if (value<33 || value>126 || value=='#') return usage();
        value=url[++j];
    }
    fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0 || connect(fd,addr,16)) return ioerror();
    n=snprintf(head,384,"%s %s HTTP/1.0\r\nHost: %.*s\r\n\r\n",
        head_only ? "HEAD" : "GET", url[at] ? &url[at] : "/", at-7, &url[7]);
    if (n<0 || n>=384 || send_all(fd,head,n)) return ioerror();

    authority=at;
    at=0;
    arg=0;
    while (1) {
        n=read(fd,buf,256);
        if (n<=0) break;
        i=0;
        while (i<n && arg<2) {
            value=buf[i];
            i++;
            if (value==10) {
                if (!at || head[at-1]!=13) return badresp();
                head[at-1]=0;
                if (!arg) {
                    if (at<13 || strncmp(head,"http/1.",7) || head[8]!=' ' || head[12]>' ')
                        return badresp();
                    value=atoi(&head[9]);
                    if (value==200) arg=1;
                    /* Bits for 301, 302, 303, 307 and 308. */
                    else if (value>=301 && value<=308 && ((0xc7 >> (value-301)) & 1)) arg=-1;
                    else return badresp();
                } else if (at==1) {
                    if (arg<0) {
                        if (arg==-1 || argv[2][0]<'2') return badresp();
                        close(fd);
                        /* Reuse the address buffer for the next mode argument. */
                        addr[0]=argv[2][0]-2;
                        addr[1]=0;

                        execl("/spool/bin/fetch-http","fetch-http",redirected,addr,argv[3],0);
                        return ioerror();
                    }
                    arg=2;
                } else if (arg<0) {
                    if (!strncmp(head,"location:",9)) {
                        if (arg==-2) return badresp();
                        j=9;
                        while (head[j]==' ' || head[j]==9) j++;
                        while (j<at-1 && head[at-2]<=' ') head[--at-1]=0;
                        value=at-j-1;
                        if (head[j]!='/') authority=0;
                        else if (head[j+1]=='/') return badresp();
                        if (value<1 || value+authority>159) return badresp();
                        memcpy(redirected,url,authority);
                        memcpy(redirected+authority,&head[j],value+1);
                        arg=-2;
                    }
                }
                else if (!strncmp(head,"transfer-encoding:",18)) return badresp();
                else if (!strncmp(head,"content-length:",15)) {
                    if (sized || content_length(&head[15],left,addr)) return badresp();
                    sized=1;
                    low=left[0];
                    high=left[1];
                }
                at=0;
            } else {
                if (at==383 || !value) return badresp();
                if (arg>=0 || at<9) value=tolower(value);
                head[at]=value;
                at++;
            }
        }
        if (arg==2) {
            if (head_only) {
                if (!sized) return badresp();
                return puts(addr)!=0;
            }
            if (out<0) {
                out=open_output(head,destination);
                if (out<0) return ioerror();
            }
            j=n-i;
            if (sized && !high && low>=0 && j>low) j=low;
            if (send_all(out,&buf[i],j)) {
                n=-1;
                break;
            }
            if (sized) {
                if (low>=0 && low<j) high--;
                low-=j;
                if (!(low | high)) break;
            }
        }
    }
    value=0;
    if (n<0) value=ioerror();
    else if (arg!=2 || (low | high)) value=badresp();
    if (out<=1) return value;
    n=close(out);
    if (!value) {
        if (!n && !rename(head,destination)) return 0;
        value=ioerror();
    }
    unlink(head);
    return value;
}
