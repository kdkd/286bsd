#include <ctype.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#define HEADER_BYTES 256

static int deadline;

static int second(void)
{
    int stamp[4];
    if (gettimeofday(stamp,0)) return deadline;
    return stamp[0];
}

static int ready(int fd, int event)
{
    int watch[3];
    if (second()-deadline>=0) return 0;
    watch[0]=fd;
    watch[1]=event;
    return poll(watch,1,2000)==1 && (watch[2] & (event | POLLHUP));
}

static int line(int fd, char *buf, int *budget)
{
    int used=0, last;
    while (*budget && used<HEADER_BYTES-1) {
        if (!ready(fd,POLLIN) || read(fd,buf+used,1)!=1) break;
        *budget=*budget-1;
        last=buf[used++];
        if (last=='\n') {
            if (used<2 || buf[used-2]!='\r') return -1;
            buf[used-2]=0;
            return used-2;
        }
        if (last!='\t' && last!='\r' && (last<' ' || last>126)) return -1;
        if (used>1 && buf[used-2]=='\r') return -1;
    }
    return -1;
}

static int send_all(int fd, char *bytes, int n)
{
    int sent;
    while (n>0) {
        if (!ready(fd,POLLOUT)) return 1;
        sent=write(fd,bytes,n);
        if (sent<=0) return 1;
        bytes+=sent;
        n-=sent;
    }
    return 0;
}

static int send_header(int fd, char *status, int size)
{
    char header[88];
    int count=snprintf(header,sizeof header,"HTTP/1.1 %s\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",status,size);
    return count<0 || count>=sizeof header || send_all(fd,header,count);
}

/* A URL selects one public filename directly beneath the configured root. */
static int filename(char *full, char *root, char *uri)
{
    char *end, *scan;
    int ch;
    if (*uri++!='/') return 1;
    end=strchr(uri,'?');
    if (end) *end=0;
    if (!*uri) uri="index.html";
    if (*uri=='.' || strlen(uri)+strlen(root)>60) return 1;
    scan=uri;
    while ((ch=*scan++)) {
        if (!isalnum(ch) && !strchr("._-",ch)) return 1;
    }
    strcpy(full,root);
    if (root[strlen(root)-1]!='/') strcat(full,"/");
    strcat(full,uri);
    return 0;
}

static int parse_range(char *buf, int *offset)
{
    int n=0, digit;
    while (*buf==' ' || *buf=='\t') buf++;
    if (strncmp(buf,"bytes=",6) || !isdigit(buf[6])) return 1;
    buf+=6;
    while (isdigit(*buf)) {
        digit=*buf++-'0';
        if (n<0 || n>6553 || (n==6553 && digit>5)) return 1;
        n=n*10+digit;
    }
    if (*buf++!='-') return 1;
    while (*buf==' ' || *buf=='\t') buf++;
    if (*buf) return 1;
    *offset=n;
    return 0;
}

static void file_reply(int fd, int file, int head, int start)
{
    char buf[192];
    int info[3], position[2];
    int end, n, sent;
    if (fstat(file,info) || (info[0]&S_IFMT)!=S_IFREG || info[2]) {
        send_header(fd,"404 Not Found",0);
        return;
    }
    end=info[1];
    if (head) start=0;
    if (start && (start^0x8000)>=(end^0x8000)) {
        n=snprintf(buf,sizeof buf,"HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */%u\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",end);
        if (n>0 && n<sizeof buf) send_all(fd,buf,n);
        return;
    }
    if (start) {
        position[0]=start;
        position[1]=0;
        if (lseek32(file,position,SEEK_SET)) {
            send_header(fd,"500 Internal Server Error",0);
            return;
        }
        n=snprintf(buf,sizeof buf,"HTTP/1.1 206 Partial Content\r\nContent-Length: %u\r\nContent-Range: bytes %u-%u/%u\r\nConnection: close\r\n\r\n",
            end-start,start,end-1,end);
        if (n<0 || n>=sizeof buf || send_all(fd,buf,n)) return;
    } else if (send_header(fd,"200 OK",end)) return;
    if (head) return;
    while (start!=end) {
        n=end-start;
        if (n<0 || n>sizeof buf) n=sizeof buf;
        sent=read(file,buf,n);
        if (sent<=0) return;
        deadline=second()+8;
        if (send_all(fd,buf,sent)) return;
        start+=sent;
    }
}

static void request(int fd, char *root)
{
    char buf[HEADER_BYTES], full[62];
    char *uri, *version;
    int budget=2048, offset=0, head, file, n, seen=0, ignore=0;
    deadline=second()+8;
    if (line(fd,buf,&budget)<0) return;
    uri=strchr(buf,' ');
    if (!uri) return;
    *uri++=0;
    version=strchr(uri,' ');
    if (!version) return;
    *version++=0;
    if (strcmp(version,"HTTP/1.0") && strcmp(version,"HTTP/1.1")) return;
    head=!strcmp(buf,"HEAD");
    if (!head && strcmp(buf,"GET")) {
        send_header(fd,"501 Not Implemented",0);
        return;
    }
    if (filename(full,root,uri)) {
        send_header(fd,"404 Not Found",0);
        return;
    }
    while ((n=line(fd,buf,&budget))>0) {
        for (file=0; file<n; file++) buf[file]=tolower(buf[file]);
        if (!strncmp(buf,"if-range:",9)) ignore=1;
        if (!strncmp(buf,"range:",6)) {
            if (seen || parse_range(buf+6,&offset)) ignore=1;
            seen=1;
        }
    }
    if (n<0) return;
    file=open(full,O_RDONLY);
    if (file<0) {
        send_header(fd,"404 Not Found",0);
        return;
    }
    file_reply(fd,file,head,ignore ? 0 : offset);
    close(file);
}

int main(int argc, char **argv)
{
    char addr[16]={16,AF_INET};
    int directory[3];
    int port, listener, client;
    if (argc!=3 || argv[2][0]!='/' || strlen(argv[2])>39 || (port=atoi(argv[1]))<1 ||
        stat(argv[2],directory) || (directory[0]&S_IFMT)!=S_IFDIR) {
        fputs("usage: httpfiles PORT /directory\n",stderr);
        return 2;
    }
    addr[2]=port>>8;
    addr[3]=port;
    listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (listener<0 || bind(listener,addr,16) || listen(listener,1)) {
        fputs("httpfiles: cannot listen\n",stderr);
        return 1;
    }
    while ((client=accept(listener,0,0))>=0) {
        request(client,argv[2]);
        close(client);
    }
    return 1;
}
