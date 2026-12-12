#include <ctype.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int usage(void)
{
    fputs("usage: fetch [-s | -o FILE] URL\r\n", stderr);
    return 2;
}

static int hex_value(int byte)
{
    if (isdigit(byte)) return byte-'0';
    byte=tolower(byte)-'a';
    return byte>=0 && byte<6 ? byte+10 : -1;
}

/* Decode a Unix FTP pathname after separating the URL authority. */
static int ftp_path(char *path)
{
    char *out=path;
    int byte, high, low;
    while (*path) {
        byte=*path++;
        if (byte=='%') {
            high=hex_value(path[0]);
            if (high<0) return 1;
            low=hex_value(path[1]);
            if (low<0) return 1;
            byte=16*high+low;
            path+=2;
        } else if (byte=='?' || byte==';') return 1;
        if (byte<32 || byte>126) return 1;
        *out++=byte;
    }
    *out=0;
    return 0;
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
    char *fragment, *host, *port, *filename;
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
    if (!strncmp(url,"ftp://",6)) {
        host=url+6;
        filename=strchr(host,'/');
        if (!filename || filename==host || !filename[1]) return usage();
        *filename++=0;
        if (strchr(host,'@') || ftp_path(filename)) return usage();
        port=strchr(host,':');
        if (port) {
            *port++=0;
            if (!*host || !*port) return usage();
        } else port="21";
        if (!strcmp(output,"-") || (mode[0]&1)) {
            arguments[0]="ftpget";
            arguments[1]=(mode[0]&1) ? "size" : "get";
            arguments[2]=host;
            arguments[3]=port;
            arguments[4]=filename;
            arguments[5]=0;
            execv("/spool/bin/ftpget",arguments);
            execv("/usr/local/bin/ftpget",arguments);
        } else {
            arguments[0]="fetch-ftp";
            arguments[1]=host;
            arguments[2]=port;
            arguments[3]=filename;
            arguments[4]=output;
            arguments[5]=0;
            execv("/spool/bin/fetch-data",arguments);
            execv("/usr/local/bin/fetch-data",arguments);
        }
        return ioerror();
    }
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
    n=snprintf(head,384,"%s %s HTTP/1.1\r\nHost: %.*s\r\nConnection: close\r\n\r\n",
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
    execv("/usr/local/bin/fetch-http", arguments);
    fputs("fetch: cannot start HTTP client\r\n", stderr);
    return 1;
}
