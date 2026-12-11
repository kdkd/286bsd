#include <fcntl.h>
#include <string.h>
#include <sys/dirent.h>
#include <unistd.h>

#define PATHLEN 64
#define ENTMAX 72
#define LASTLV 36
#define BASEPOS 38

int ioerr(void)
{
    write(2,"pax: archive I/O error\r\n",24);
    return 1;
}

int main(int argc, char **argv)
{
    unsigned char block[512];
    char path[PATHLEN];
    char entry[ENTMAX];
    /* Each level saves a cursor and parent path length. */
    int parents[40];
    int arg, fd, remain, blocks, i, n, offset, octal, level;

    if (argc<3 || strcmp(argv[1],"-w")) {
        write(2,"usage: pax -w FILE [FILE ...]\r\n",31);
        return 2;
    }
    /* The last two operands are the end-of-archive blocks. */
    for (arg=2; arg<argc+2; arg++) {
        if (arg<argc) {
            n=strlen(argv[arg]);
            if (!n || n>=PATHLEN) return ioerr();
            memcpy(path,argv[arg],n+1);
        }
        level=0;
        parents[0]=0;
        for (;;) {
            fd=-1;
            remain=0;
            blocks=0;
            if (arg<argc) {
                fd=open(path,O_RDONLY);
                if (fd<0 || fstat(fd,block) || block[0] ||
                    (block[1]!=128 && block[1]!=64) ||
                    block[4] || block[5]) {
                    write(2,"pax: cannot archive ",20);
                    write(2,path,strlen(path));
                    write(2,"\r\n",2);
                    return 1;
                }
                /* Keep the unsigned file length as sectors and a tail. */
                blocks=block[3]>>1;
                remain=block[2]+(block[3]&1)*256;
                if (block[1]==64) {
                    blocks=0;
                    remain=-1;
                }
            }
            if (!parents[level]) {
                memset(block,0,512);
                if (fd>=0) {
                    i=0;
                    while (path[i]=='/') i++;
                    n=strlen(path)-i;
                    if (n) memcpy(block,&path[i],n);
                    else block[0]='.';
                    memset(&block[100],'0',48);
                    memcpy(&block[104],"644",3);
                    block[107]=0;
                    block[115]=0;
                    block[123]=0;
                    block[135]=0;
                    block[147]=0;
                    block[156]='0';
                    octal=remain;
                    if (remain<0) {
                        memcpy(&block[104],"755",3);
                        block[156]='5';
                        octal=0;
                    }
                    for (i=134; i>=132; i--) {
                        block[i]='0'+octal%8;
                        octal=octal>>3;
                    }
                    octal=blocks;
                    for (i=131; octal; i--) {
                        block[i]='0'+octal%8;
                        octal=octal>>3;
                    }
                    memset(&block[148],' ',8);
                    memcpy(&block[257],"ustar",5);
                    memcpy(&block[263],"00",2);
                    for (i=0; i<512; i++) octal=octal+block[i];
                    block[154]=0;
                    for (i=153; i>=148; i--) {
                        block[i]='0'+octal%8;
                        octal=octal>>3;
                    }
                }
                for (;;) {
                    offset=0;
                    while (offset<512) {
                        i=write(1,&block[offset],512-offset);
                        if (i<1) return ioerr();
                        offset=offset+i;
                    }
                    if (blocks) {
                        n=512;
                        blocks--;
                    } else {
                        if (remain<=0) break;
                        n=remain;
                        remain=0;
                    }
                    offset=0;
                    while (offset<n) {
                        i=read(fd,&block[offset],n-offset);
                        if (i<1) return ioerr();
                        offset=offset+i;
                    }
                    if (n<512) memset(&block[n],0,512-n);
                }
            }
            if (remain<0) {
                if (lseek(fd,parents[level],SEEK_SET)<0) return ioerr();
                for (;;) {
                    /* A buffer just large enough for the next entry reads one. */
                    for (i=12;i<=ENTMAX;i=i+4) {
                        n=getdirentries(fd,entry,i,&parents[BASEPOS]);
                        if (n>=0) break;
                    }
                    if (n<=0) break;
                    if (entry[8]!='.' || (entry[7]!=1 &&
                        (entry[7]!=2 || entry[9]!='.'))) break;
                }
                if (n<0) return ioerr();
                if (n) {
                    parents[level]=lseek(fd,0,SEEK_CUR);
                    offset=strlen(path);
                    parents[level+1]=offset;
                    if (path[offset-1]!='/') {
                        path[offset]='/';
                        offset++;
                    }
                    n=entry[7];
                    if (offset+n>=PATHLEN || level==LASTLV) return ioerr();
                    memcpy(&path[offset],&entry[8],n+1);
                    level=level+2;
                    parents[level]=0;
                    close(fd);
                    continue;
                }
            }
            if (fd>=0) close(fd);
            if (!level) break;
            level=level-2;
            path[parents[level+1]]=0;
        }
    }
    return 0;
}
