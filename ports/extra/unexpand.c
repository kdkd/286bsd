#include <fcntl.h>
#include <string.h>
#include <unistd.h>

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

static int unexpand_fd(int fd, int all)
{
    char input[128];
    char output[136];
    int n, i, ch, used, pending=0, leading=1;
    /* Keep track of column zero on lines wider than a 16-bit counter. */
    int column=0, blocks=0, upper=0;

    while ((n=read(fd,input,128))>0) {
        used=0;
        for (i=0; i<n; i++) {
            ch=input[i];
            if (ch==' ' && (all || leading)) {
                pending++;
                if (column==7) {
                    if (pending>1) output[used++]='\t';
                    else output[used++]=' ';
                    pending=0;
                }
            } else if (ch=='\t') {
                pending=0;
                output[used++]=ch;
                column=7;
            } else {
                while (pending) {
                    output[used++]=' ';
                    pending--;
                }
                output[used++]=ch;
                if (ch=='\n') {
                    column=blocks=upper=0;
                    leading=1;
                    continue;
                }
                if (ch!=' ') leading=0;
                if (ch=='\b') {
                    if (column) column--;
                    else if (blocks || upper) {
                        column=7;
                        if (blocks) blocks--;
                        else {
                            blocks=32767;
                            upper--;
                        }
                    }
                    continue;
                }
            }
            column++;
            if (column==8) {
                column=0;
                if (blocks==32767) {
                    blocks=0;
                    upper++;
                } else blocks++;
            }
        }
        if (emit(output,used)) return 1;
    }
    if (n<0) return 1;
    for (i=0;i<pending;i++) output[i]=' ';
    return emit(output,pending);
}

int main(int argc, char **argv)
{
    int opt, all=0, fd, status=0;
    while ((opt=getopt(argc,argv,"a"))!=-1) {
        if (opt!='a') {
            write(2,"usage: unexpand [-a] [FILE ...]\r\n",33);
            return 2;
        }
        all=1;
    }
    if (optind==argc) return unexpand_fd(0,all);
    while (optind<argc) {
        fd=0;
        if (strcmp(argv[optind],"-")) fd=open(argv[optind],O_RDONLY);
        if (fd<0) {
            write(2,"unexpand: cannot open ",22);
            write(2,argv[optind],strlen(argv[optind]));
            write(2,"\r\n",2);
            status=1;
        } else {
            if (unexpand_fd(fd,all)) status=1;
            if (fd) close(fd);
        }
        optind++;
    }
    return status;
}
