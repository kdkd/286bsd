#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

int usage(void)
{
    write(2,"usage: fetch [-o -] http://HOST[:PORT][/PATH]\r\n",47);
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

int main(int argc, char **argv)
{
    char addr[16];
    char buf[256];
    char head[384];
    int arg, fd, at, i, j, n, value, left;

    arg=1;
    if (argc==4 && strcmp(argv[1],"-o")==0 && strcmp(argv[2],"-")==0) arg=3;
    else if (argc!=2) return usage();
    n=strlen(argv[arg]);
    if (n>255) return usage();
    memcpy(buf,argv[arg],n+1);
    if (strncmp(buf,"http://",7)) return usage();
    memset(addr,0,16);
    addr[0]=16;
    addr[1]=AF_INET;
    addr[3]=80;
    at=7;
    while (buf[at] && buf[at]!=':' && buf[at]!='/') at++;
    if (at==7) return usage();
    memcpy(head,&buf[7],at-7);
    head[at-7]=0;
    if (buf[at]==':') {
        at++;
        j=at;
        value=0;
        n=buf[at]-'0';
        while (n>=0 && n<=9) {
            if (value<0 || value>6553 || value==6553 && n>5) return usage();
            value=value*10+n;
            at++;
            n=buf[at]-'0';
        }
        if (j==at || !value) return usage();
        addr[2]=value>>8;
        addr[3]=value;
    }
    value=buf[at];
    if (value && value!='/') return usage();
    if (resolve(head,&addr[4])) {
        write(2,"fetch: cannot resolve host\r\n",28);
        return 1;
    }

    memcpy(head,"GET ",4);
    i=4;
    j=at;
    if (!value) {
        head[i]='/';
        i++;
    }
    while (value) {
        if (value<33 || value>126 || value=='#') return usage();
        head[i]=value;
        i++;
        j++;
        value=buf[j];
    }
    memcpy(&head[i]," HTTP/1.0\r\nHost: ",17);
    i=i+17;
    for (j=7; j<at; j++) {
        head[i]=buf[j];
        i++;
    }
    memcpy(&head[i],"\r\n\r\n",4);
    at=i+4;
    fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0 || connect(fd,addr,16)) return ioerror();
    i=0;
    while (i<at) {
        n=write(fd,&head[i],at-i);
        if (n<1) return ioerror();
        i=i+n;
    }

    at=0;
    arg=0;
    left=-1;
    while (1) {
        n=read(fd,buf,256);
        if (n<0) return ioerror();
        if (!n) break;
        i=0;
        while (i<n && arg<2) {
            value=buf[i];
            i++;
            if (value==10) {
                if (!at || head[at-1]!=13) return badresp();
                head[at-1]=0;
                if (!arg) {
                    if (at<14 || strncmp(head,"http/1.",7) ||
                        strncmp(&head[8]," 200 ",5)) return badresp();
                    arg=1;
                } else if (at==1) arg=2;
                else if (!strncmp(head,"transfer-encoding:",18)) return badresp();
                else if (!strncmp(head,"content-length:",15)) {
                    if (left>=0) return badresp();
                    j=15;
                    value=head[j];
                    while (value==' ' || value==9) {
                        j++;
                        value=head[j];
                    }
                    if (value<'0' || value>'9') return badresp();
                    left=0;
                    while (value>='0' && value<='9') {
                        if (left>3276 || left==3276 && value>'7') return badresp();
                        left=left*10+value-'0';
                        j++;
                        value=head[j];
                    }
                    while (value==' ' || value==9) {
                        j++;
                        value=head[j];
                    }
                    if (value) return badresp();
                }
                at=0;
            } else {
                if (at==383 || !value) return badresp();
                if (value>='A' && value<='Z') value=value+32;
                head[at]=value;
                at++;
            }
        }
        if (arg==2) {
            if (left>=0 && n-i>left) n=i+left;
            j=n-i;
            while (i<n) {
                value=write(1,&buf[i],n-i);
                if (value<1) return ioerror();
                i=i+value;
            }
            if (left>=0) left=left-j;
            if (!left) break;
        }
    }
    if (arg!=2 || left>0) return badresp();
    return 0;
}
