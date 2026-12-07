#include <fcntl.h>
#include <unistd.h>
#include <string.h>

int usage(void)
{
    write(2, "usage: dd [if=FILE] [of=FILE] [bs=BYTES] [count=BLOCKS]\r\n", 57);
    return 2;
}

int ioerror(void)
{
    write(2, "dd: input or output error\r\n", 27);
    return 1;
}

int main(int argc, char **argv)
{
    char buf[512];
    int i, at, n, digit, from=0, to=0, block=512, count=-1;

    for (i=1; i<argc; i++) {
        if (strncmp(argv[i], "if=", 3)==0) from=i;
        else if (strncmp(argv[i], "of=", 3)==0) to=i;
        else {
            if (strncmp(argv[i], "bs=", 3)==0) at=3;
            else if (strncmp(argv[i], "count=", 6)==0) at=6;
            else return usage();
            if (!argv[i][at]) return usage();
            n=0;
            while (argv[i][at]) {
                digit=argv[i][at]-'0';
                if (digit<0 || digit>9 || n>3276 || n==3276 && digit>7) return usage();
                n=n*10+digit;
                at++;
            }
            if (argv[i][0]=='b') block=n;
            else count=n;
        }
    }
    if (block<1 || block>512) return usage();
    if (from && to && strcmp(&argv[from][3],&argv[to][3])==0 &&
        strcmp(&argv[from][3],"-")!=0) return usage();
    if (from && strcmp(&argv[from][3],"-")!=0) {
        from=open(&argv[from][3],O_RDONLY);
        if (from<0) return ioerror();
    } else from=0;
    if (to && strcmp(&argv[to][3],"-")!=0) {
        to=open(&argv[to][3],O_WRONLY|O_CREAT|O_TRUNC);
        if (to<0) return ioerror();
    } else to=1;

    while (count!=0) {
        at=0;
        while (at<block) {
            n=read(from,&buf[at],block-at);
            if (n<0) return ioerror();
            if (!n) break;
            at=at+n;
        }
        if (!at) break;
        i=0;
        while (i<at) {
            n=write(to,&buf[i],at-i);
            if (n<1) return ioerror();
            i=i+n;
        }
        if (count>0) count--;
    }
    if (from>2) close(from);
    if (to>2) close(to);
    return 0;
}
