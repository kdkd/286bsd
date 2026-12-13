#include <ctype.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define MAX_STOPS 100
static int stops[MAX_STOPS];
static int stop_count;

static int tab_list(char *word)
{
    int count=0, stop, digit, previous=0;

    while (count<MAX_STOPS) {
        stop=0;
        while (isdigit(*word)) {
            digit=*word-'0';
            if (stop>3276 || (stop==3276 && digit>7)) return 1;
            stop=stop*10+digit;
            word++;
        }
        if (stop<=previous) return 1;
        stops[count++]=stop;
        previous=stop;
        if (!*word) {
            stop_count=count;
            return 0;
        }
        if (*word!=',' && *word!=' ') return 1;
        word++;
        while (*word==' ') word++;
    }
    return 1;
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

static int tab_spaces(int column, int blocks, int width)
{
    int stop;

    if (stop_count==1) return width-column;
    if (!blocks) {
        for (stop=0; stop<stop_count; stop++)
            if (stops[stop]>column) return stops[stop]-column;
    }
    return 1;
}

static int expand_fd(int fd)
{
    char input[128];
    char output[128];
    int n, i, ch, spaces, column=0, blocks=0, used=0;
    int width=stops[stop_count-1];

    while ((n=read(fd,input,128))>0) {
        for (i=0; i<n; i++) {
            ch=input[i];
            if (ch=='\t') {
                spaces=tab_spaces(column,blocks,width);
                column+=spaces;
                while (spaces) {
                    output[used++]=' ';
                    if (used==128) {
                        if (emit(output,used)) return 1;
                        used=0;
                    }
                    spaces--;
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
    char *msg="usage: expand [-t TABLIST] [FILE ...]\r\n";
    write(2,msg,strlen(msg));
    return 2;
}

int main(int argc, char **argv)
{
    int arg=1, opt, explicit=0, fd, status=0;
    char *number;

    stops[0]=8;
    stop_count=1;
    while (arg<argc && argv[arg][0]=='-' && isdigit(argv[arg][1])) {
        if (tab_list(argv[arg]+1)) return usage();
        explicit=1;
        arg++;
    }
    optind=arg;
    while ((opt=getopt(argc,argv,"t:"))!=-1) {
        if (opt!='t' || tab_list(optarg)) return usage();
        explicit=1;
    }
    if (!explicit && optind==1 && argc==2 && isdigit(argv[1][0])) {
        number=argv[1];
        while (isdigit(*number)) number++;
        if (!*number && !tab_list(argv[1])) optind++;
    }
    if (optind==argc) return expand_fd(0);
    while (optind<argc) {
        fd=0;
        if (strcmp(argv[optind],"-")) fd=open(argv[optind],O_RDONLY);
        if (fd<0) {
            write(2,"expand: cannot open ",20);
            write(2,argv[optind],strlen(argv[optind]));
            write(2,"\r\n",2);
            status=1;
        } else {
            if (expand_fd(fd)) status=1;
            if (fd) close(fd);
        }
        optind++;
    }
    return status;
}
