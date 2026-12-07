#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define RX 8
#define TX 136

/* Session bytes hold the parser state, ECHO and SGA, and pending CRs. */
int tnopt(int fd, char *s)
{
    int cmd, opt, reply, want;

    cmd=s[0]; opt=s[TX+2]; reply=0;
    want=cmd&1;
    if (cmd<253) {
        if (opt==1 || opt==3) {
            if (s[opt]==want) return 0;
            s[opt]=want;
            reply=cmd+2;
        } else if (want) reply=254;
    } else if (opt==3) {
        if (s[2]==want) return 0;
        s[2]=want;
        reply=cmd-2;
    } else if (want) {
        reply=252;
    }
    if (!reply) return 0;
    s[TX]=255; s[TX+1]=reply;
    return write(fd,&s[TX],3)!=3;
}

int tnread(int fd, char *s)
{
    int i, n, out, c, state;

    n=read(fd,&s[RX],128);
    if (n<=0) return n;
    out=RX;
    for (i=RX; i<RX+n; i++) {
        c=s[i]; state=s[0];
        if (!state) {
            if (c==255) s[0]=1;
            else {
                if (c || !s[4]) { s[out]=c; out++; }
                s[4]=c==13;
            }
        } else if (state==1) {
            s[0]=0;
            if (c==255) { s[out]=c; out++; s[4]=0; }
            else if (c==250) s[0]=2;
            else if (c>=251 && c<=254) s[0]=c;
        } else if (state==2) {
            if (c==255) s[0]=3;
        } else if (state==3) {
            s[0]=2;
            if (c==240) s[0]=0;
        } else {
            s[TX+2]=c;
            if (tnopt(fd,s)) return -1;
            s[0]=0;
        }
    }
    if (out>RX && write(1,&s[RX],out-RX)!=out-RX) return -1;
    return 1;
}

int tnkey(int fd, char *s)
{
    int n, c;

    n=read(0,&s[TX],1);
    if (n<=0) return n;
    c=s[TX];
    if (s[6]) {
        if (c==13 || c==10) {
            puts("");
            if (s[7]=='q' || s[7]=='c') return 0;
            s[6]=0; s[7]=0; s[5]=c==13;
        } else {
            if (!s[7]) s[7]=c;
            putchar(c);
        }
        return 1;
    }
    if (c==29) {
        write(1,"\r\ntelnet> ",10);
        s[6]=1;
        return 1;
    }
    if (c==10 && s[5]) { s[5]=0; return 1; }
    s[5]=c==13;
    if (c==10 || c==13) { s[TX]=13; s[TX+1]=10; n=2; }
    if (c==255) { s[TX+1]=255; n=2; }
    if (!s[1] && write(1,&s[TX],n)!=n) return -1;
    if (write(fd,&s[TX],n)!=n) return -1;
    return 1;
}

int main(int argc, char **argv)
{
    char addr[16];
    char state[139];
    int p[6];
    int fd, port, i, n;

    if (argc<2 || argc>3) { puts("usage: telnet host [port]"); return 2; }
    port=23;
    if (argc==3) {
        port=0;
        for (i=0; argv[2][i]; i++) {
            n=argv[2][i]-'0';
            if (n<0 || n>9 || port<0 || port>6553 || port==6553 && n>5) return 2;
            port=port*10+n;
        }
        if (!port) return 2;
    }
    memset(addr,0,16);
    addr[0]=16; addr[1]=AF_INET; addr[2]=port>>8; addr[3]=port;
    if (resolve(argv[1],&addr[4])) { puts("telnet: unknown host"); return 1; }
    fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0 || connect(fd,addr,16)) { puts("telnet: connection failed"); return 1; }
    write(1,"Connected to ",13); write(1,argv[1],strlen(argv[1])); puts(".");
    puts("Escape character is '^]'.");

    memset(state,0,8);
    p[0]=0; p[1]=POLLIN; p[3]=fd; p[4]=POLLIN;
    while (1) {
        if (poll(p,2,-1)<1 || (p[5]&(POLLERR|POLLNVAL))) return 1;
        if (p[5]&POLLIN) {
            n=tnread(fd,state);
            if (n<0) return 1;
            if (!n) break;
        }
        if (p[2]&POLLIN) {
            n=tnkey(fd,state);
            if (n<0) return 1;
            if (!n) break;
        }
    }
    puts("Connection closed.");
    return close(fd);
}
