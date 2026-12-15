#include <stdio.h>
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

static char *type_name(int type)
{
    if (type==S_IFDIR) return "Directory";
    if (type==S_IFCHR) return "Character Device";
    if (type==S_IFIFO) return "FIFO";
    return "Regular File";
}

static void print_mode(int mode, int style, int field)
{
    int group, bits, special;
    char *types="?pc?d?b?-?l?s?w?", *fields="LMH", *execute;

    if (style!='S') {
        if (field=='H') mode=(mode>>12)&15;
        else if (field=='M') mode=(mode>>9)&7;
        else if (field=='L') mode=mode&0777;
        printf("%o", mode);
        return;
    }
    if (!field) putchar(types[(mode>>12)&15]);
    for (group=2; group>=0; group--) {
        if (field && field!=fields[group]) continue;
        bits=(mode>>(3*group))&7;
        special=mode&(01000<<group);
        putchar(bits&4 ? 'r' : '-');
        putchar(bits&2 ? 'w' : '-');
        execute=group ? "Ss" : "Tt";
        if (special) putchar(execute[bits&1]);
        else putchar(bits&1 ? 'x' : '-');
    }
}

/* With no name, validate the format before printing any file results. */
static int render(char *format, char *name, int *info)
{
    int code, style, field;

    while (*format) {
        code=*format++;
        if (code=='%') {
            code=*format++;
            style=0;
            field=0;
            if (code=='S' || code=='O') {
                style=code;
                code=*format++;
            }
            if (code=='H' || code=='M' || code=='L') {
                field=code;
                code=*format++;
            }
            if (code=='p') {
                if (name) print_mode(info[0], style, field);
                continue;
            }
            if (style || field) {
                if (style || field!='H' || code!='T') return 1;
                if (name) fputs(type_name(info[0]&S_IFMT), stdout);
                continue;
            }
            if (code=='N') {
                if (name) fputs(name, stdout);
                continue;
            }
            if (code=='z') {
                if (name) printsz(info[1], info[2]);
                continue;
            }
            if (code=='T') {
                if (name && (info[0]&S_IFMT)==S_IFDIR) putchar('/');
                else if (name && (info[0]&0111)) putchar('*');
                continue;
            }
            if (code=='n') code=10;
            else if (code=='t') code=9;
            else if (code!='%') return 1;
        }
        if (name) putchar(code);
    }
    return 0;
}

int main(int argc, char **argv)
{
    int info[3];
    int i, option, quiet=0, newline=1, status=0;
    char *format=0;

    opterr=0;
    while ((option=getopt(argc, argv, "f:nq"))!=-1) {
        if (option=='f') format=optarg;
        else if (option=='n') newline=0;
        else if (option=='q') quiet=1;
        else break;
    }
    i=optind;
    if (option!=-1 || i>=argc) {
        fputs("usage: stat [-nq] [-f FORMAT] FILE ...\r\n", stderr);
        return 2;
    }
    if (format && render(format, 0, info)) {
        fputs("stat: invalid format\r\n", stderr);
        return 2;
    }
    while (i<argc) {
        if (stat(argv[i], info)) {
            if (!quiet) {
                fputs("stat: cannot read ", stderr);
                fputs(argv[i], stderr);
                fputs("\r\n", stderr);
            }
            status=1;
        } else if (format) {
            render(format, argv[i], info);
            if (newline) putchar(10);
        } else {
            fputs(argv[i], stdout);
            if ((info[0]&S_IFMT)==S_IFDIR) fputs(": directory, ", stdout);
            else if ((info[0]&S_IFMT)==S_IFCHR) fputs(": character device, ", stdout);
            else fputs(": regular file, ", stdout);
            printsz(info[1], info[2]);
            fputs(" bytes", stdout);
            if (newline) putchar(10);
        }
        i++;
    }
    return status;
}
