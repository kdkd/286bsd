#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <string.h>
#include <unistd.h>

enum { FTP_GET, FTP_PUT, FTP_NAMES, FTP_DETAILS };

/* For PASV return the port in the reply. Otherwise return the FTP code. */
int reply(int fd, int pasv)
{
    char line[160];
    int at, code, multi, n, part, port;

    multi=0;
    while (1) {
        at=0;
        while (1) {
            if (read(fd,&line[at],1)!=1) return 0;
            n=line[at];
            if (n==10) break;
            if (!n || at==158) return 0;
            at++;
        }
        if (!at || line[at-1]!=13) return 0;
        line[at-1]=0;
        code=0;
        if (at>=5) code=atoi(line);
        if (!multi) {
            if (code<100 || code>599) return 0;
            if (line[3]==' ') break;
            if (line[3]!='-') return 0;
            multi=code;
        } else if (code==multi && line[3]==' ') break;
    }
    if (!pasv) return code;
    if (code!=227) return 0;
    at=4;
    while (line[at] && line[at]!='(') at++;
    if (!line[at]) return 0;
    at++;
    port=0;
    for (part=0; part<6; part++) {
        code=0;
        n=line[at]-'0';
        if (n<0 || n>9) return 0;
        while (n>=0 && n<=9) {
            code=code*10+n;
            if (code>255) return 0;
            at++;
            n=line[at]-'0';
        }
        if (part<5) {
            if (line[at]!=',') return 0;
            at++;
        } else if (line[at]!=')') return 0;
        if (part>=4) port=(port<<8)|code;
    }
    return port;
}

int usage(void)
{
    write(2,"usage: ftpget HOST PORT REMOTE-PATH\r\n",37);
    write(2,"       ftp get|put HOST PORT REMOTE-PATH\r\n",42);
    write(2,"       ftp ls|dir HOST PORT REMOTE-PATH\r\n",41);
    return 2;
}

int failure(void)
{
    write(2,"ftpget: incomplete or rejected transfer\r\n",41);
    return 1;
}

int main(int argc, char **argv)
{
    char addr[16];
    char buf[160];
    int ctrl, data, mode=FTP_GET, first=1, i, n, port, length;

    if (argc==5) {
        first=2;
        if (!strcmp(argv[1],"put")) mode=FTP_PUT;
        else if (!strcmp(argv[1],"ls")) mode=FTP_NAMES;
        else if (!strcmp(argv[1],"dir")) mode=FTP_DETAILS;
        else if (strcmp(argv[1],"get")) return usage();
    } else if (argc!=4) return usage();
    memset(addr,0,16);
    port=0;
    for (i=0; argv[first+1][i]; i++) {
        n=argv[first+1][i]-'0';
        if (n<0 || n>9 || port<0 || port>6553 ||
            (port==6553 && n>5)) return usage();
        port=port*10+n;
    }
    length=strlen(argv[first+2]);
    if (!port || (!length && mode<FTP_NAMES) || length>152) return usage();
    for (i=0; i<length; i++) {
        n=argv[first+2][i];
        if (n<32 || n>126) return usage();
    }
    if (resolve(argv[first],&addr[4])) {
        write(2,"ftpget: cannot resolve host\r\n",29);
        return 1;
    }
    addr[0]=16;
    addr[1]=AF_INET;
    addr[2]=port>>8;
    addr[3]=port;
    ctrl=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (ctrl<0 || connect(ctrl,addr,16) || reply(ctrl,0)!=220) return failure();
    if (write(ctrl,"USER anonymous\r\n",16)!=16) return failure();
    n=reply(ctrl,0);
    if (n==331) {
        if (write(ctrl,"PASS anonymous@\r\n",17)!=17) return failure();
        n=reply(ctrl,0);
    }
    if (n!=230 || write(ctrl,"TYPE I\r\n",8)!=8 || reply(ctrl,0)!=200) return failure();
    if (write(ctrl,"PASV\r\n",6)!=6) return failure();
    port=reply(ctrl,1);
    if (!port) return failure();
    /* Use the connected server's address with the passive port. */
    addr[2]=port>>8;
    addr[3]=port;
    data=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (data<0 || connect(data,addr,16)) return failure();
    if (mode==FTP_PUT) memcpy(buf,"STOR",4);
    else if (mode==FTP_NAMES) memcpy(buf,"NLST",4);
    else if (mode==FTP_DETAILS) memcpy(buf,"LIST",4);
    else memcpy(buf,"RETR",4);
    i=4;
    if (length) {
        buf[i++]=' ';
        memcpy(&buf[i],argv[first+2],length);
        i+=length;
    }
    buf[i++]=13;
    buf[i++]=10;
    if (write(ctrl,buf,i)!=i) return failure();
    n=reply(ctrl,0);
    if (n!=125 && n!=150) return failure();
    /* Reuse the argument and pathname offsets as stream descriptors. */
    first=data;
    length=1;
    if (mode==FTP_PUT) {
        first=0;
        length=data;
    }
    while (1) {
        n=read(first,buf,160);
        if (n<0) return failure();
        if (!n) break;
        port=0;
        while (port<n) {
            i=write(length,&buf[port],n-port);
            if (i<1) return failure();
            port=port+i;
        }
    }
    if (close(data)) return failure();
    n=reply(ctrl,0);
    if (n!=226 && n!=250) return failure();
    return 0;
}
