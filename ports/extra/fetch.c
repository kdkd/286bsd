#include <ctype.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

int usage(void)
{
    write(2, "usage: fetch [-s | -o FILE] http://HOST[:PORT][/PATH]\r\n", 55);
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

static int send_all(int fd, char *data, int size)
{
    int sent, offset = 0;

    while (offset < size) {
        sent = write(fd, &data[offset], size - offset);
        if (sent < 1) return 1;
        offset += sent;
    }
    return 0;
}

/* Stage a named download in the destination directory for rename. */
static int open_output(char *temp, char *destination)
{
    int prefix = strlen(destination);

    while (prefix && destination[prefix - 1] != '/') prefix--;
    if (prefix > 60) return -1;
    memcpy(temp, destination, prefix);
    memcpy(&temp[prefix], ".f0", 4);
    temp[prefix + 2] = 'a' + (getpid() & 15);
    if (!strcmp(temp, destination)) return -1;
    return open(temp, O_WRONLY | O_CREAT | O_EXCL, 0644);
}

/* Parse a 32-bit length in two words using base-256 arithmetic. */
static int content_length(char *text, int *size, char *digits)
{
    int digit, low, high, upper, lower_word = 0, upper_word = 0;

    while ((digit = *text) == ' ' || digit == 9) text++;
    while (*text == '0' && isdigit(text[1])) text++;
    digit = *text - '0';
    if (digit < 0 || digit > 9) return 1;
    while (digit >= 0 && digit <= 9) {
        low = (lower_word & 255) * 10 + digit;
        high = ((lower_word >> 8) & 255) * 10 + (low >> 8);
        upper = (upper_word & 255) * 10 + (high >> 8);
        lower_word = (high << 8) | (low & 255);
        high = ((upper_word >> 8) & 255) * 10 + (upper >> 8);
        if (high > 255) return 1;
        upper_word = (high << 8) | (upper & 255);
        *digits++ = *text++;
        digit = *text - '0';
    }
    size[0] = lower_word;
    size[1] = upper_word;
    *digits = 0;
    while ((digit = *text) == ' ' || digit == 9) text++;
    return digit != 0;
}

int main(int argc, char **argv)
{
    char addr[16] = "\020\002\000\120"; /* length, AF_INET, port 80 */
    char buf[256];
    char head[384];
    int left[2];
    char *destination = 0;
    int arg, fd, at, i, j, n, value, sized=0, out=1, low=0, high=0;

    arg=1;
    if (argc==3 && !strcmp(argv[1],"-s")) arg=2;
    else if (argc==4 && !strcmp(argv[1],"-o")) {
        arg=3;
        if (strcmp(argv[2],"-")) {
            destination=argv[2];
            out=-1;
        }
    }
    else if (argc!=2) return usage();
    n=strlen(argv[arg]);
    if (n>255) return usage();
    memcpy(buf,argv[arg],n+1);
    if (strncmp(buf,"http://",7)) return usage();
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

    j=at;
    while (value) {
        if (value<33 || value>126 || value=='#') return usage();
        value=buf[++j];
    }
    fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0 || connect(fd,addr,16)) return ioerror();
    if (send_all(fd,argc==3 ? "HEAD " : "GET ",argc==3 ? 5 : 4)) return ioerror();
    if (j==at) {
        if (send_all(fd,"/",1)) return ioerror();
    } else if (send_all(fd,&buf[at],j-at)) return ioerror();
    if (send_all(fd," HTTP/1.0\r\nHost: ",17) ||
        send_all(fd,&buf[7],at-7) || send_all(fd,"\r\n\r\n",4)) return ioerror();

    at=0;
    arg=0;
    while (1) {
        n=read(fd,buf,256);
        if (n<=0) break;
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
                    low=left[0];
                    high=left[1];
                }
                at=0;
            } else {
                if (at==383 || !value) return badresp();
                head[at]=tolower(value);
                at++;
            }
        }
        if (arg==2) {
            if (argc==3) {
                if (!sized) return badresp();
                if (puts(addr)) return ioerror();
                return 0;
            }
            if (out<0) {
                out=open_output(head,destination);
                if (out<0) return ioerror();
            }
            j=n-i;
            if (sized && !high && low>=0 && j>low) j=low;
            if (send_all(out,&buf[i],j)) {
                n=-1;
                break;
            }
            if (sized) {
                if (low>=0 && low<j) high--;
                low-=j;
                if (!(low | high)) break;
            }
        }
    }
    value=0;
    if (n<0) value=ioerror();
    else if (arg!=2 || (low | high)) value=badresp();
    if (out<=1) return value;
    n=close(out);
    if (!value && !n && !rename(head,destination)) return 0;
    unlink(head);
    if (value) return value;
    return ioerror();
}
