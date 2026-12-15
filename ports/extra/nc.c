#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int usage(void)
{
    fputs("usage: nc [-w SECONDS] HOST PORT | nc -l [-w SECONDS] [ADDRESS] PORT\n", stderr);
    return 2;
}

int ioerror(void)
{
    fputs("nc: connection or I/O failed\n", stderr);
    return 1;
}

static int decimal(char *text, int limit, int last, int *result)
{
    int value=0, digit;

    while (*text) {
        digit=*text++-'0';
        if (digit<0 || digit>9 || value<0 || value>limit ||
            (value==limit && digit>last)) return 1;
        value=value*10+digit;
    }
    *result=value;
    return !value;
}

int main(int argc, char **argv)
{
    char addr[16];
    char sendbuf[128];
    char recvbuf[128];
    int p[14];
    int at, n, value, fd, listening=0, timeout=-1, input_closed=0;

    while ((at=getopt(argc,argv,"lw:"))!=-1) {
        if (at=='l') listening=1;
        else if (at=='w' && !decimal(optarg,3,2,&value)) timeout=value*1000;
        else return usage();
    }
    n=argc-optind;
    if (n!=2 && (!listening || n!=1)) return usage();
    memset(addr,0,16);
    addr[0]=16;
    addr[1]=AF_INET;
    if (decimal(argv[argc-1],6553,5,&value)) return usage();
    if (n==2 && resolve(argv[optind],&addr[4])) {
        fputs("nc: unknown host\n", stderr);
        return 1;
    }
    addr[2]=value>>8;
    addr[3]=value;
    fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0) return ioerror();
    if (listening) {
        if (bind(fd,addr,16) || listen(fd,1)) return ioerror();
        at=accept(fd,0,0);
        if (at<0 || close(fd)) return ioerror();
        fd=at;
    } else if (connect(fd,addr,16)) return ioerror();

    memset(p,0,28);
    p[3]=fd;
    p[6]=1;
    /* The last five words hold the buffer positions and the peer EOF state. */
    while (1) {
        p[0]=-1;
        p[1]=0;
        p[4]=0;
        p[7]=0;
        if (p[9]<p[10]) p[4]=POLLOUT;
        else if (!input_closed) {
            p[0]=0;
            p[1]=POLLIN;
        }
        if (p[11]<p[12]) p[7]=POLLOUT;
        else if (!p[13]) p[4]=p[4]|POLLIN;
        if (!p[1] && !p[4] && !p[7]) break;
        n=poll(p,3,timeout);
        if (!n) {
            fputs("nc: idle timeout\n",stderr);
            return 1;
        }
        if (n<0 || (p[2]&(POLLERR|POLLNVAL)) ||
            (p[5]&(POLLERR|POLLHUP|POLLNVAL)) ||
            (p[8]&(POLLERR|POLLHUP|POLLNVAL))) return ioerror();
        if (p[8]&POLLOUT) {
            at=p[11];
            n=write(1,&recvbuf[at],p[12]-at);
            if (n<1) return ioerror();
            p[11]=at+n;
        }
        if (p[5]&POLLOUT) {
            at=p[9];
            n=write(fd,&sendbuf[at],p[10]-at);
            if (n<1) return ioerror();
            p[9]=at+n;
        }
        if (p[5]&POLLIN) {
            n=read(fd,recvbuf,128);
            if (n<0) return ioerror();
            if (n) {
                p[11]=0;
                p[12]=n;
            } else p[13]=1;
        }
        if (p[2]&(POLLIN|POLLHUP)) {
            n=read(0,sendbuf,128);
            if (n<0) return ioerror();
            if (n) {
                p[9]=0;
                p[10]=n;
            } else {
                input_closed=1;
                if (shutdown(fd,SHUT_WR)) return ioerror();
            }
        }
    }
    return close(fd);
}
