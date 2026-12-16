#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATHLEN 64
#define ENTMAX 72
#define WALK_FRAME 4
#define LASTLV (18*WALK_FRAME)
#define BASEPOS (LASTLV+WALK_FRAME)
#define BLOCK_BASE 16384
#define ONE_FS 64
#ifndef DIRENT_ONE
#define DIRENT_ONE 0x8000
#endif

int usage(void)
{
    fputs("usage: du [-a | -d DEPTH | -s] [-cx] [-h | -k] [FILE ...]\r\n",stderr);
    return 2;
}

int ioerr(char *path)
{
    fprintf(stderr,"du: cannot read or total %s\r\n",path);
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
    tail=9-at;
    return write(1,&digits[at],tail)==tail;
}

int human_size(int low, int high)
{
    int whole, fraction, tail=0, unit, tenth;
    char *suffix="BKMGT";

    if (!high && low<2) return printf("%dB",low*512)>=0;
    /* Keep 11 fractional bits, with up to 10 additional bits in tail. */
    if (!high && low<2048) {
        unit=1;
        whole=low>>1;
        fraction=(low&1)<<10;
    } else if (high<128) {
        unit=2;
        whole=(high<<3)+(low>>11);
        fraction=low&2047;
    } else {
        unit=3;
        whole=high>>7;
        fraction=((high&127)<<4)+(low>>10);
        tail=low&1023;
    }
    tenth=0;
    if (whole<10) {
        tenth=(fraction*10+1024+((tail*10)>>10))>>11;
        if (tenth==10) {
            whole++;
            tenth=0;
        }
    } else if (fraction>=1024) {
        whole++;
        if (whole==1024) {
            whole=1;
            unit++;
        }
    }
    if (whole<10) return printf("%d.%d%c",whole,tenth,suffix[unit])>=0;
    return printf("%d%c",whole,suffix[unit])>=0;
}

int report(char *path, int low, int high, int mode)
{
    int blocks;

    if (mode&4) {
        blocks=((low+1)>>1)+((high&1)<<13);
        high=(high>>1)+(blocks>>14);
        low=blocks&(BLOCK_BASE-1);
    }
    if (mode&16) {
        if (!human_size(low,high)) return 0;
    } else if (!number(low,high)) return 0;
    return printf("\t%s\r\n",path)>=0;
}

int parse_depth(char *value)
{
    int depth=0, digit;

    if (!*value) return -1;
    while (*value) {
        digit=*value++-'0';
        if (digit<0 || digit>9 || depth>(32767-digit)/10) return -1;
        depth=depth*10+digit;
    }
    return depth;
}

int main(int argc, char **argv)
{
    char path[PATHLEN];
    char entry[ENTMAX];
    unsigned char st[6];
    /* Save each parent directory's cursor, path length, and running total. */
    int walk[BASEPOS+4];
    int *frame, *total;
    char *option;
    int arg=1, fd, fd_depth, is_dir, n, i, depth, mode=0, low, high;
    int report_depth=-1, status=0, filesystem;

    while (arg<argc) {
        option=argv[arg];
        if (*option!='-' || !option[1]) break;
        option++;
        arg++;
        if (*option=='-' && !option[1]) break;
        while (*option) {
            n=*option++;
            switch (n) {
            case 'a': mode=mode|1; break;
            case 's': mode=mode|2; break;
            case 'k': mode=(mode&~16)|4; break;
            case 'h': mode=(mode&~4)|16; break;
            case 'c': mode=mode|32; break;
            case 'x': mode=mode|ONE_FS; break;
            case 'd':
                if (!*option) {
                    if (arg==argc) return usage();
                    option=argv[arg++];
                }
                report_depth=parse_depth(option);
                if (report_depth<0) return usage();
                option="";
                break;
            default: return usage();
            }
        }
    }
    if ((mode&3)==3 || ((mode&3) && report_depth>=0)) return usage();
    if (mode&2) report_depth=0;
    if (report_depth<0 || report_depth>LASTLV/WALK_FRAME)
        report_depth=LASTLV/WALK_FRAME;
    report_depth=report_depth*WALK_FRAME;
    total=&walk[BASEPOS];
    total[2]=0;
    total[3]=0;
    do {
        if (arg==argc) {
            memcpy(path,".",2);
        } else {
            n=strlen(argv[arg]);
            if (!n || n>=PATHLEN) {
                status=ioerr(argv[arg]);
                arg++;
                continue;
            }
            memcpy(path,argv[arg],n+1);
        }
        depth=0;
        fd=-1;
        fd_depth=-1;
        /* The VFS synthesizes "." and ".." at directory cookies 0 and 1. */
        walk[0]=2;
        walk[2]=0;
        walk[3]=0;
        for (;;) {
            frame=&walk[depth];
            is_dir=fd_depth==depth;
            if (!is_dir) {
#ifdef __SUBC__
                if (stat(path,(struct stat *)st)) {
#else
                if (stat(path,st)) {
#endif
                    status=ioerr(path);
                    if (!depth) break;
                    depth=depth-WALK_FRAME;
                    path[frame[1-WALK_FRAME]]=0;
                    continue;
                }
                st[1]=st[1]&0xf0;
                is_dir=st[1]==64;
                if (is_dir && (mode&ONE_FS)) {
                    n=getdirfsid(path);
                    if (n<0) return ioerr(path);
                    if (!depth) filesystem=n;
                    else if (n!=filesystem) is_dir=0;
                }
            }
            low=0;
            high=0;
            if (is_dir) {
                if (fd_depth!=depth) {
                    /* Save the parent's cursor only when descending. */
                    if (fd>=0) {
                        i=lseek(fd,0,SEEK_CUR);
                        if (i<0 || close(fd)) return ioerr(path);
                        frame[-WALK_FRAME]=i;
                    }
                    fd=open(path,O_RDONLY);
                    if (fd<0) return ioerr(path);
                    if (lseek(fd,frame[0],SEEK_SET)<0) return ioerr(path);
                    fd_depth=depth;
                }
                n=getdirentries(fd,entry,DIRENT_ONE|ENTMAX,&walk[BASEPOS]);
                if (n<0) return ioerr(path);
                if (n) {
                    i=strlen(path);
                    frame[1]=i;
                    if (path[i-1]!='/') {
                        path[i]='/';
                        i++;
                    }
                    n=entry[7];
                    if (i+n>=PATHLEN || depth==LASTLV) {
                        path[frame[1]]=0;
                        status=ioerr(path);
                        continue;
                    }
                    memcpy(&path[i],&entry[8],n+1);
                    depth=depth+WALK_FRAME;
                    frame[WALK_FRAME]=2;
                    frame[WALK_FRAME+2]=0;
                    frame[WALK_FRAME+3]=0;
                    continue;
                }
                close(fd);
                fd=-1;
                fd_depth=-1;
                low=frame[2];
                high=frame[3];
            } else if (st[1]==128) {
                /* Shift the little-endian byte count by nine, then round. */
                low=(st[3]>>1)+((st[4]&127)<<7);
                high=(st[4]>>7)+(st[5]<<1);
                if (st[2] | (st[3]&1)) low++;
                high=high+(low>>14);
                low=low&(BLOCK_BASE-1);
            }
            n=!depth;
            if (n || (mode&1) || (is_dir && depth<=report_depth))
                if (!report(path,low,high,mode)) return ioerr(path);
            if (n) {
                if (!(mode&32)) break;
                frame=total;
            } else {
                depth=depth-WALK_FRAME;
                frame=frame-WALK_FRAME;
                path[frame[1]]=0;
            }
            low=frame[2]+low;
            high=frame[3]+high+(low>>14);
            if (high>=BLOCK_BASE) return ioerr(path);
            frame[2]=low&(BLOCK_BASE-1);
            frame[3]=high;
            if (n) break;
        }
        arg++;
    } while (arg<argc);
    if ((mode&32) && !report("total",total[2],total[3],mode))
        return 1;
    return status;
}
