#include <ctype.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static int tab_width(char *word)
{
    int width=0, digit;
    while (*word) {
        if (!isdigit(*word)) return 0;
        digit=*word-'0';
        if (width>3276 || (width==3276 && digit>7)) return 0;
        width=width*10+digit;
        word++;
    }
    return width;
}

static int emit(char *buf, int used)
{
    int offset=0, count;
    while (offset<used) {
        count=write(1,&buf[offset],used-offset);
        if (count<=0) return 1;
        offset+=count;
    }
    return 0;
}

static int expand_fd(int fd, int width)
{
    char input[128];
    char output[128];
    int n, i, ch, column=0, blocks=0, used=0;

    while ((n=read(fd,input,128))>0) {
        for (i=0; i<n; i++) {
            ch=input[i];
            if (ch=='\t') {
                while (column<width) {
                    output[used++]=' ';
                    if (used==128) {
                        if (emit(output,used)) return 1;
                        used=0;
                    }
                    column++;
                }
            } else {
                output[used++]=ch;
                if (used==128) {
                    if (emit(output,used)) return 1;
                    used=0;
                }
                if (ch=='\n') {
                    column=0;
                    blocks=0;
                    continue;
                }
                if (ch=='\b') {
                    if (column) column--;
                    else if (blocks) {
                        blocks--;
                        column=width-1;
                    }
                    continue;
                }
                column++;
            }
            if (column==width) {
                column=0;
                if (blocks<32767) blocks++;
            }
        }
    }
    return emit(output,used) || n<0;
}

static int usage(void)
{
    char *msg="usage: expand [-t WIDTH] [FILE ...]\r\n";
    write(2,msg,strlen(msg));
    return 2;
}

int main(int argc, char **argv)
{
    int width=8, opt, explicit=0, fd, status=0;
    while ((opt=getopt(argc,argv,"t:"))!=-1) {
        if (opt!='t') return usage();
        width=tab_width(optarg);
        if (!width) return usage();
        explicit=1;
    }
    if (!explicit && optind==1 && argc==2 && isdigit(argv[1][0])) {
        opt=tab_width(argv[1]);
        if (opt) {
            width=opt;
            optind++;
        }
    }
    if (optind==argc) return expand_fd(0,width);
    while (optind<argc) {
        fd=0;
        if (strcmp(argv[optind],"-")) fd=open(argv[optind],O_RDONLY);
        if (fd<0) {
            write(2,"expand: cannot open ",20);
            write(2,argv[optind],strlen(argv[optind]));
            write(2,"\r\n",2);
            status=1;
        } else {
            if (expand_fd(fd,width)) status=1;
            if (fd) close(fd);
        }
        optind++;
    }
    return status;
}
