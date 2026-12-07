#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int printsz(int low, int high)
{
    int part[4];
    char digits[10];
    int i, value, rest, count=0;

    /* Divide the unsigned size in base 256 using 16-bit arithmetic. */
    for (i=0; i<4; i=i+2) {
        value=low;
        if (i) value=high;
        part[2-i]=value>>8;
        part[3-i]=value%256;
        if (part[2-i]<0) part[2-i]=part[2-i]+256;
        if (part[3-i]<0) part[3-i]=part[3-i]+256;
    }
    for (;;) {
        rest=0;
        for (i=0; i<4; i++) {
            value=rest*256+part[i];
            part[i]=value/10;
            rest=value%10;
        }
        digits[count]=rest+'0';
        count++;
        if (!part[0] && !part[1] && !part[2] && !part[3]) break;
    }
    while (count) {
        count--;
        putchar(digits[count]);
    }
    return 0;
}

int main(int argc, char **argv)
{
    int info[3];
    int i=1, size=0, status=0;

    if (argc>1 && !strcmp(argv[1], "-f")) {
        if (argc<4 || strcmp(argv[2], "%z")) i=argc;
        else {
            i=3;
            size=1;
        }
    }
    if (argc<=i) {
        write(2, "usage: stat [-f %z] FILE ...\r\n", 30);
        return 2;
    }
    while (i<argc) {
        if (stat(argv[i], info)) {
            write(2, "stat: cannot read ", 18);
            write(2, argv[i], strlen(argv[i]));
            write(2, "\r\n", 2);
            status=1;
        } else {
            if (!size) {
                fputs(argv[i], stdout);
                if (info[0]==S_IFDIR) fputs(": directory, ", stdout);
                else if (info[0]==S_IFCHR) fputs(": character device, ", stdout);
                else fputs(": regular file, ", stdout);
            }
            printsz(info[1], info[2]);
            if (!size) fputs(" bytes", stdout);
            putchar(10);
        }
        i++;
    }
    return status;
}
