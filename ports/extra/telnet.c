#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#define TTYPE 24
#define NAWS 31
#define TTYPE_ENABLED 8
#define NAWS_ENABLED 9
#define SUB_COUNT 10
#define SUB_OPTION 11
#define SUB_VALUE 12
#define RX 16
#define TX (RX+128)
#define ESCAPE_LINE (TX+3)
#define ESCAPE_BYTES 16

static int tnterminal(int fd)
{
    char reply[37], *name;
    int n, c;

    name = getenv("TERM");
    reply[0] = 255;
    reply[1] = 250;
    reply[2] = TTYPE;
    reply[3] = 0;
    n = 4;
    if (name) {
        while (*name && n < 35) {
            c = *name++;
            if (c < 33 || c > 126) break;
            if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
            reply[n++] = c;
        }
    }
    if (n == 4) {
        memcpy(reply + n, "ANSI", 4);
        n += 4;
    }
    reply[n++] = 255;
    reply[n++] = 240;
    return write(fd, reply, n) != n;
}

static int tnwindow(int fd)
{
    int size[4], i, c, n = 3;
    char *dimensions = (char *)size;
    char reply[13];

    size[0] = 25;
    size[1] = 80;
    if (ioctl(0, TIOCGWINSZ, size)) ioctl(1, TIOCGWINSZ, size);
    reply[0] = 255;
    reply[1] = 250;
    reply[2] = NAWS;
    /* Reverse the little-endian rows and columns for the wire. */
    for (i = 3; i >= 0; i--) {
        c = dimensions[i];
        reply[n++] = c;
        if (c == 255) reply[n++] = c;
    }
    reply[n++] = 255;
    reply[n++] = 240;
    return write(fd, reply, n) != n;
}

/* Session bytes hold negotiation state, pending CRs, and escape input. */
int tnopt(int fd, char *s)
{
    int cmd, opt, reply, want, slot;

    cmd=s[0]; opt=s[TX+2]; reply=0;
    want=cmd&1;
    if (cmd<253) {
        if (opt==1 || opt==3) {
            if (s[opt]==want) return 0;
            s[opt]=want;
            reply=cmd+2;
        } else if (want) reply=254;
    } else if (opt==3 || opt==TTYPE || opt==NAWS) {
        slot=2;
        if (opt==TTYPE) slot=TTYPE_ENABLED;
        if (opt==NAWS) slot=NAWS_ENABLED;
        if (s[slot]==want) return 0;
        s[slot]=want;
        reply=cmd-2;
    } else if (want) {
        reply=252;
    }
    if (!reply) return 0;
    s[TX]=255; s[TX+1]=reply;
    if (write(fd,&s[TX],3)!=3) return 1;
    if (cmd==253 && opt==NAWS) return tnwindow(fd);
    return 0;
}

int tnread(int fd, char *s)
{
    int i, n, out, c, state, sub;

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
            else if (c==250) { s[0]=2; s[SUB_COUNT]=0; }
            else if (c>=251 && c<=254) s[0]=c;
        } else if (state==2) {
            sub=s[SUB_COUNT];
            if (c==255) s[0]=3;
            else if (sub<3) {
                s[SUB_OPTION+sub]=c;
                s[SUB_COUNT]=sub+1;
            }
        } else if (state==3) {
            s[0]=2;
            if (c==240) {
                s[0]=0;
                if (s[TTYPE_ENABLED] && s[SUB_COUNT]==2 && s[SUB_OPTION]==TTYPE &&
                    s[SUB_VALUE]==1 && tnterminal(fd)) return -1;
            } else s[SUB_COUNT]=3;
        } else {
            s[TX+2]=c;
            if (tnopt(fd,s)) return -1;
            s[0]=0;
        }
    }
    if (out>RX && write(1,&s[RX],out-RX)!=out-RX) return -1;
    return 1;
}

static int tnescape(int c, char *s)
{
    char *line = &s[ESCAPE_LINE];
    int n = s[7];

    if (c==13 || c==10) {
        puts("");
        if (!n) { s[6]=0; return 1; }
        line[n]=0;
        s[7]=0;
        if (!strcmp(line,"quit") || !strcmp(line,"close")) return 0;
        if (!strcmp(line,"status")) puts("Connected.");
        else puts("Commands: close, help, quit, status");
        write(1,"telnet> ",8);
    } else if (c==8 || c==127) {
        if (n) { s[7]=n-1; write(1,"\b \b",3); }
    } else if (c>=32 && c<127 && n<ESCAPE_BYTES-1) {
        line[n]=c;
        s[7]=n+1;
        putchar(c);
    }
    return 1;
}

int tnkey(int fd, char *s)
{
    int n, c;

    n=read(0,&s[TX],1);
    if (n<=0) return n;
    c=s[TX];
    if (c==10 && s[5]) { s[5]=0; return 1; }
    s[5]=c==13;
    if (s[6]) return tnescape(c,s);
    if (c==29) {
        write(1,"\r\ntelnet> ",10);
        s[6]=1;
        return 1;
    }
    if (c==10 || c==13) { s[TX]=13; s[TX+1]=10; n=2; }
    if (c==255) { s[TX+1]=255; n=2; }
    if (!s[1] && write(1,&s[TX],n)!=n) return -1;
    if (write(fd,&s[TX],n)!=n) return -1;
    return 1;
}

int main(int argc, char **argv)
{
    char addr[16];
    char state[ESCAPE_LINE+ESCAPE_BYTES];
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

    memset(state,0,RX);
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
