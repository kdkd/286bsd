#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

int usage(void)
{
    char *message = "usage: fetch [-s | -o -] http://HOST[:PORT][/PATH]\r\n";
    write(2, message, strlen(message));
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

/* Parse a 32-bit length in two words using base-256 arithmetic. */
static int content_length(char *text, int *size, char *digits)
{
    int digit, low, high, upper;

    while (*text == ' ' || *text == 9) text++;
    while (*text == '0' && text[1] >= '0' && text[1] <= '9') text++;
    digit = *text - '0';
    if (digit < 0 || digit > 9) return 1;
    size[0] = 0;
    size[1] = 0;
    while (digit >= 0 && digit <= 9) {
        low = (size[0] & 255) * 10 + digit;
        high = ((size[0] >> 8) & 255) * 10 + (low >> 8);
        upper = (size[1] & 255) * 10 + (high >> 8);
        size[0] = (high << 8) | (low & 255);
        high = ((size[1] >> 8) & 255) * 10 + (upper >> 8);
        if (high > 255) return 1;
        size[1] = (high << 8) | (upper & 255);
        *digits++ = *text++;
        digit = *text - '0';
    }
    *digits = 0;
    while (*text == ' ' || *text == 9) text++;
    return *text != 0;
}

int main(int argc, char **argv)
{
    char addr[16];
    char buf[256];
    char head[384];
    int left[2];
    int arg, fd, at, i, j, n, value, sized=0;

    arg=1;
    if (argc==3 && !strcmp(argv[1],"-s")) arg=2;
    else if (argc==4 && strcmp(argv[1],"-o")==0 && strcmp(argv[2],"-")==0) arg=3;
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

    if (argc==3) {
        memcpy(head,"HEAD ",5);
        i=5;
    } else {
        memcpy(head,"GET ",4);
        i=4;
    }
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
                    if (sized || content_length(&head[15],left,addr)) return badresp();
                    sized=1;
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
            if (argc==3) {
                if (!sized) return badresp();
                j=strlen(addr);
                if (write(1,addr,j)!=j || write(1,"\r\n",2)!=2) return ioerror();
                return 0;
            }
            if (sized && !left[1] && left[0]>=0 && n-i>left[0]) n=i+left[0];
            j=n-i;
            while (i<n) {
                value=write(1,&buf[i],n-i);
                if (value<1) return ioerror();
                i=i+value;
            }
            if (sized) {
                if (left[0]>=0 && left[0]<j) left[1]=left[1]-1;
                left[0]=left[0]-j;
                if (!left[0] && !left[1]) break;
            }
        }
    }
    if (arg!=2 || (sized && (left[0] || left[1]))) return badresp();
    return 0;
}
