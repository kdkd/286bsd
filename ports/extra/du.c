#include <fcntl.h>
#include <string.h>
#include <sys/dirent.h>
#include <unistd.h>

#define PATHLEN 64
#define ENTMAX 72
#define WALK_FRAME 4
#define LASTLV (18*WALK_FRAME)
#define BASEPOS (LASTLV+WALK_FRAME)
#define BLOCK_BASE 16384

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

/* Count blocks in two base-16384 words so each addition fits a signed int. */
int number(int low, int high)
{
    char digits[9];
    int at=9, carry, tail;

    while (1) {
        carry=high%10;
        high=high/10;
        /* 16384 is 10*1638+4. */
        tail=carry*4+low%10;
        at=at-1;
        digits[at]='0'+tail%10;
        low=low/10+carry*1638+tail/10;
        if (!low && !high) break;
    }
    return write(1,&digits[at],9-at)==9-at;
}

int main(int argc, char **argv)
{
    char path[PATHLEN];
    char entry[ENTMAX];
    unsigned char st[6];
    /* Save each parent directory's cursor, path length, and running total. */
    int walk[BASEPOS+2];
    int arg, fd, n, i, at, depth, mode=0, low, high;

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
        walk[3]=0;
        for (;;) {
            fd=open(path,O_RDONLY);
            if (fd<0 || fstat(fd,st)) return ioerr();
            low=0;
            high=0;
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
                    depth=depth+WALK_FRAME;
                    walk[depth]=0;
                    walk[depth+2]=0;
                    walk[depth+3]=0;
                    continue;
                }
                low=walk[depth+2];
                high=walk[depth+3];
            } else if (st[1]==128) {
                /* Shift the little-endian byte count by nine, then round. */
                low=(st[3]>>1)+((st[4]&127)<<7);
                high=(st[4]>>7)+(st[5]<<1);
                if (st[2] || (st[3]&1)) low++;
                if (low==BLOCK_BASE) {
                    low=0;
                    high++;
                }
            }
            close(fd);
            if (!depth || (!(mode&2) && ((mode&1) || st[1]==64))) {
                n=low;
                i=high;
                if (mode&4) {
                    n=(low>>1)+(low&1)+(high&1)*(BLOCK_BASE/2);
                    i=high>>1;
                    if (n==BLOCK_BASE) {
                        n=0;
                        i++;
                    }
                }
                if (!number(n,i) || write(1,"\t",1)!=1) return ioerr();
                n=strlen(path);
                if (write(1,path,n)!=n || write(1,"\r\n",2)!=2) return ioerr();
            }
            if (!depth) break;
            depth=depth-WALK_FRAME;
            path[walk[depth+1]]=0;
            low=walk[depth+2]+low;
            high=walk[depth+3]+high;
            if (low>=BLOCK_BASE) {
                low=low-BLOCK_BASE;
                high++;
            }
            if (high>=BLOCK_BASE) return ioerr();
            walk[depth+2]=low;
            walk[depth+3]=high;
        }
    }
    return 0;
}
