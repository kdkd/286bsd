#include <ctype.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int usage(void)
{
    fputs("usage: fetch [-s | -o FILE] http://HOST[:PORT][/PATH]\r\n", stderr);
    return 2;
}

static int ioerror(void)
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

/* Compact dot segments in place, leaving the query string untouched. */
static void normalize_path(char *path)
{
    char *in=path+1, *out=in, *start;
    int size;

    while (*in && *in!='?') {
        start=in;
        while (*in && *in!='/' && *in!='?') in++;
        size=in-start;
        if (*start=='.' && (size==1 || size==2 && start[1]=='.')) {
            if (size==2 && out>path+1) {
                out--;
                while (out>path+1 && out[-1]!='/') out--;
            }
            if (*in=='/') in++;
        } else {
            memmove(out,start,size);
            out+=size;
            if (*in=='/') *out++=*in++;
        }
    }
    memmove(out,in,strlen(in)+1);
}

int main(int argc, char **argv)
{
    char *arguments[6];
    char addr[16] = "\020\002\000\120"; /* length, AF_INET, port 80 */
    char head[384];
    char url[160];
    char *fragment;
    /* The low bit selects HEAD. The remaining bits allow four redirects. */
    char *mode="8";
    char *output="-";
    int index=1;
    int at, value, n, j, fd;

    if (argc==4 && !strcmp(argv[0],"fetch-redirect")) {
        mode=argv[2];
        output=argv[3];
        if (!isdigit(mode[0]) || mode[1]) return usage();
    } else if (argc==3 && !strcmp(argv[1],"-s")) {
        mode="9";
        index=2;
    } else if (argc==4 && !strcmp(argv[1],"-o")) {
        output=argv[2];
        index=3;
    } else if (argc!=2) return usage();

    if (strlen(argv[index])>=sizeof url) return usage();
    strcpy(url,argv[index]);
    fragment=strchr(url,'#');
    if (fragment) *fragment=0;
    if (strncmp(url,"http://",7)) return usage();
    at=7;
    while ((value=url[at]) && value!=':' && value!='/' && value!='?') at++;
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
    if (!value || value=='?') {
        if (strlen(url)+1>=sizeof url) return usage();
        memmove(url+at+1,url+at,strlen(url+at)+1);
        url[at]='/';
    } else if (value!='/') return usage();
    if (resolve(head,&addr[4])) {
        write(2,"fetch: cannot resolve host\r\n",28);
        return 1;
    }

    j=at;
    value=url[j];
    while (value) {
        if (value<33 || value>126) return usage();
        value=url[++j];
    }
    normalize_path(url+at);
    fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0 || connect(fd,addr,16)) return ioerror();
    n=snprintf(head,384,"%s %s HTTP/1.0\r\nHost: %.*s\r\n\r\n",
        (mode[0]&1) ? "HEAD" : "GET", &url[at], at-7, &url[7]);
    if (n<0 || n>=384 || send_all(fd,head,n)) return ioerror();

    /* The response reader inherits the open connection across exec. */
    addr[0]='0'+fd;
    addr[1]=0;
    arguments[0]="fetch-http";
    arguments[1]=url;
    arguments[2]=mode;
    arguments[3]=output;
    arguments[4]=addr;
    arguments[5]=0;
    execv("/spool/bin/fetch-http", arguments);
    fputs("fetch: cannot start HTTP client\r\n", stderr);
    return 1;
}
