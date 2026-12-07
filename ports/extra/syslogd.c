#include <netinet/in.h>
#include <sys/socket.h>

int main(int argc, char **argv)
{
    char packet[506];
    char peer[16];
    char line[73];
    int length[1];
    int fd, n, i, at, value;

    if (argc!=1) {
        puts("usage: syslogd");
        return 2;
    }
    fd=socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    memset(peer, 0, 16);
    peer[0]=16;
    peer[1]=AF_INET;
    peer[2]=2;
    peer[3]=2;
    if (fd<0 || bind(fd, peer, 16)) {
        puts("syslogd: cannot bind UDP port 514");
        return 1;
    }

    while (1) {
        length[0]=16;
        n=recvfrom(fd, packet, 506, 0, peer, length);
        if (n<0) {
            puts("syslogd: receive failed");
            return 1;
        }
        if (n) {
            at=0;
            for (i=4; i<8; i++) {
                value=peer[i];
                if (value>=100) {
                    line[at]='0'+value/100;
                    at++;
                }
                if (value>=10) {
                    line[at]='0'+value/10%10;
                    at++;
                }
                line[at]='0'+value%10;
                at++;
                if (i==7) line[at]=' ';
                else line[at]='.';
                at++;
            }
            for (i=0; i<n && at<72; i++) {
                value=packet[i];
                if (value<32 || value>126) value='?';
                line[at]=value;
                at++;
            }
            line[at]=0;
            if (logwrite(line)) {
                puts("syslogd: log write failed");
                return 1;
            }
        }
    }
}
