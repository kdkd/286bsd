#include <netdb.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int report(char *text, int status)
{
    write(2,text,strlen(text));
    return status;
}

static int usage(void)
{
    return report("usage: finger [-ls] [USER]@HOST[:PORT]\r\n",2);
}

static int write_all(int fd, char *text, int length)
{
    int offset=0, written;

    while (offset<length) {
        written=write(fd,&text[offset],length-offset);
        if (written<1) return 1;
        offset=offset+written;
    }
    return 0;
}

static int port_number(char *text)
{
    int port=0, digit;

    while (*text) {
        digit=*text-'0';
        if (digit<0 || digit>9 || port<0 || port>6553 ||
            (port==6553 && digit>5)) return 0;
        port=port*10+digit;
        text++;
    }
    return port;
}

static int copy_reply(int fd)
{
    unsigned char reply[256];
    int length, offset, ch;

    while ((length=read(fd,reply,256))>0) {
        for (offset=0; offset<length; offset++) {
            ch=reply[offset];
            if ((ch<32 || ch>126) && ch!=9 && ch!=10 && ch!=13)
                reply[offset]='?';
        }
        if (write_all(1,reply,length)) return 1;
    }
    return length<0;
}

int main(int argc, char **argv)
{
    char query[128];
    char host[128];
    char addr[16];
    char *target;
    int opt, detailed=0, port=79, ix=0, qlen=0, hlen=0, fd, status;

    while ((opt=getopt(argc,argv,"ls"))!=-1) {
        if (opt=='l') detailed=1;
        else if (opt=='s') detailed=0;
        else return usage();
    }
    if (optind+1!=argc) return usage();
    target=argv[optind];
    if (detailed) {
        memcpy(query,"/W",2);
        qlen=2;
        if (*target!='@') query[qlen++]=' ';
    }
    while (target[ix] && target[ix]!='@') {
        if (target[ix]<32 || target[ix]>126 || qlen>=126) return usage();
        query[qlen++]=target[ix++];
    }
    if (!target[ix]) return usage();
    query[qlen++]=13;
    query[qlen++]=10;
    ix++;
    while (target[ix] && target[ix]!=':') {
        if (target[ix]<33 || target[ix]>126 || target[ix]=='@' || hlen>=127)
            return usage();
        host[hlen++]=target[ix++];
    }
    if (!hlen) return usage();
    host[hlen]=0;
    if (target[ix]==':') port=port_number(&target[ix+1]);
    if (!port) return usage();

    memset(addr,0,16);
    addr[0]=16;
    addr[1]=AF_INET;
    addr[2]=port>>8;
    addr[3]=port;
    if (resolve(host,&addr[4])) return report("finger: unknown host\r\n",1);
    fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0) return report("finger: cannot open socket\r\n",1);
    if (connect(fd,addr,16)) {
        close(fd);
        return report("finger: connection failed\r\n",1);
    }
    status=write_all(fd,query,qlen) || copy_reply(fd);
    if (close(fd) || status) return report("finger: I/O failed\r\n",1);
    return 0;
}
