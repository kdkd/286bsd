#include <fcntl.h>
#include <string.h>
#include <sys/dirent.h>
#include <unistd.h>

#define PATHLEN 64
#define ENTMAX 72
#define LASTLV 54
#define BASEPOS 57

int usage(void)
{
    write(2,"usage: du [-a | -s] [-k] [FILE ...]\r\n",37);
    return 2;
}

int ioerr(void)
{
    write(2,"du: cannot read or total file sizes\r\n",37);
    return 1;
}

int number(int count)
{
    char digits[5];
    int at=5;

    while (1) {
        at=at-1;
        digits[at]='0'+count%10;
        count=count/10;
        if (!count) break;
    }
    return write(1,&digits[at],5-at)==5-at;
}

int main(int argc, char **argv)
{
    char path[PATHLEN];
    char entry[ENTMAX];
    unsigned char st[6];
    /* Save each parent directory's cursor, path length, and running total. */
    int walk[59];
    int arg, fd, n, i, at, depth, mode=0, total;

    arg=1;
    while (arg<argc && argv[arg][0]=='-' && argv[arg][1]) {
        if (argv[arg][1]=='-' && !argv[arg][2]) {
            arg++;
            break;
        }
        for (i=1; argv[arg][i]; i++) {
            n=argv[arg][i];
            if (n=='a') mode=mode|1;
            else if (n=='s') mode=mode|2;
            else if (n=='k') mode=mode|4;
            else return usage();
        }
        arg++;
    }
    if ((mode&3)==3) return usage();
    if (arg==argc) mode=mode|8;
    for (; arg<argc || (mode&8); arg++) {
        if (mode&8) {
            memcpy(path,".",2);
            mode=mode&7;
        } else {
            n=strlen(argv[arg]);
            if (!n || n>=PATHLEN) return ioerr();
            memcpy(path,argv[arg],n+1);
        }
        depth=0;
        walk[0]=0;
        walk[2]=0;
        for (;;) {
            fd=open(path,O_RDONLY);
            if (fd<0 || fstat(fd,st)) return ioerr();
            total=0;
            if (st[1]==64) {
                if (lseek(fd,walk[depth],SEEK_SET)<0) return ioerr();
                for (;;) {
                    for (i=12; i<=ENTMAX; i=i+4) {
                        n=getdirentries(fd,entry,i,&walk[BASEPOS]);
                        if (n>=0) break;
                    }
                    if (n<=0) break;
                    if (entry[8]!='.' || (entry[7]!=1 &&
                        (entry[7]!=2 || entry[9]!='.'))) break;
                }
                if (n<0) return ioerr();
                if (n) {
                    walk[depth]=lseek(fd,0,SEEK_CUR);
                    at=strlen(path);
                    walk[depth+1]=at;
                    if (path[at-1]!='/') {
                        path[at]='/';
                        at++;
                    }
                    n=entry[7];
                    if (at+n>=PATHLEN || depth==LASTLV) return ioerr();
                    memcpy(&path[at],&entry[8],n+1);
                    close(fd);
                    depth=depth+3;
                    walk[depth]=0;
                    walk[depth+2]=0;
                    continue;
                }
                total=walk[depth+2];
            } else if (st[1]==128) {
                if (st[5]) return ioerr();
                total=(st[3]>>1)+(st[4]<<7);
                if (st[2] || (st[3]&1)) {
                    if (total==32767) return ioerr();
                    total++;
                }
            }
            close(fd);
            if (!depth || (!(mode&2) && ((mode&1) || st[1]==64))) {
                n=total;
                if (mode&4) n=(total>>1)+(total&1);
                if (!number(n) || write(1,"\t",1)!=1) return ioerr();
                n=strlen(path);
                if (write(1,path,n)!=n || write(1,"\r\n",2)!=2) return ioerr();
            }
            if (!depth) break;
            depth=depth-3;
            path[walk[depth+1]]=0;
            if (walk[depth+2]>32767-total) return ioerr();
            walk[depth+2]=walk[depth+2]+total;
        }
    }
    return 0;
}
