#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/dirent.h>
#include <unistd.h>

#define PATHLEN 64
#define ENTMAX 72
#define LASTLV 36
#define BASEPOS 38
#define WRITE_ARCHIVE 1
#define ONE_FS 2
#ifndef DIRENT_ONE
#define DIRENT_ONE 0x8000
#endif

static int archive_fd = 1;
static int archive_flags;
static char archive_path[PATHLEN];
static char archive_temp[PATHLEN];
static char canonical_path[PATHLEN];

static void discard_archive(void)
{
    /* Process exit releases the descriptor after the name is removed. */
    if (archive_fd > 1) unlink(archive_temp);
}

int ioerr(void)
{
    discard_archive();
    fputs("pax: archive I/O error\r\n",stderr);
    return 1;
}

/* The native filesystems have no symbolic links. Fold path components
   the same way as open so alternate spellings cannot archive the output. */
static int canonical(char *out, char *path)
{
    int length = 1, part;

    out[0] = '/';
    if (*path != '/') {
        if (!getcwd(out, PATHLEN)) return 1;
        length = strlen(out);
    }
    while (*path) {
        while (*path == '/') path++;
        if (!*path) break;
        part = 0;
        while (path[part] && path[part] != '/') part++;
        if (part == 2 && path[0] == '.' && path[1] == '.') {
            while (length > 1 && out[length - 1] != '/') length--;
            if (length > 1) length--;
        } else if (part != 1 || *path != '.') {
            if (length > 1) out[length++] = '/';
            if (length + part >= PATHLEN) return 1;
            memcpy(out + length, path, part);
            length += part;
        }
        path += part;
    }
    out[length] = 0;
    return 0;
}

static int open_archive(char *path)
{
    int prefix, length, pid, i;

    length = strlen(path);
    if (!length || path[length - 1] == '/') return 1;
    if (canonical(archive_path, path) || !archive_path[1]) return 1;
    prefix = strlen(archive_path);
    while (archive_path[prefix - 1] != '/') prefix--;
    if (prefix > PATHLEN - 7) return 1;
    memcpy(archive_temp, archive_path, prefix);
    archive_temp[prefix] = '.';
    archive_temp[prefix + 1] = 't';
    pid = getpid();
    for (i = prefix + 2; i < prefix + 6; i++) {
        archive_temp[i] = 'a' + (pid & 15);
        pid = pid >> 4;
    }
    archive_temp[i] = 0;
    if (!strcmp(archive_temp, archive_path)) archive_temp[prefix + 1] = 'p';
    archive_fd = open(archive_temp, O_WRONLY | O_CREAT | O_EXCL, 0644);
    return archive_fd < 0;
}

static int excluded(char *path)
{
    if (archive_fd <= 1 || canonical(canonical_path, path)) return 0;
    return !strcmp(canonical_path, archive_path) || !strcmp(canonical_path, archive_temp);
}

static int usage(void)
{
    fputs("usage: pax -w [-X] [-f ARCHIVE] PATH ...\r\n",stderr);
    return 2;
}

static int write_block(unsigned char *block)
{
    int offset = 0, written;

    while (offset<512) {
        written=write(archive_fd,&block[offset],512-offset);
        if (written<1) return 1;
        offset+=written;
    }
    return 0;
}

int main(int argc, char **argv)
{
    unsigned char block[512];
    char path[PATHLEN];
    char entry[ENTMAX];
    /* Each level saves a cursor and parent path length. */
    int parents[40];
    char *option, *destination = 0;
    int arg=1, fd, remain, blocks, i, n, offset, octal, executable, level;
    int filesystem, descend;

    while (arg<argc) {
        option=argv[arg];
        if (option[0]!='-' || !option[1]) break;
        option++;
        arg++;
        if (*option=='-' && !option[1]) break;
        while ((n=*option++)) {
            if (n=='w') archive_flags=archive_flags|WRITE_ARCHIVE;
            else if (n=='X') archive_flags=archive_flags|ONE_FS;
            else if (n=='f') {
                if (*option) destination=option;
                else {
                    if (arg==argc) return usage();
                    destination=argv[arg++];
                }
                break;
            } else return usage();
        }
    }
    if (!(archive_flags&WRITE_ARCHIVE) || arg==argc) return usage();
    if (destination && open_archive(destination)) return ioerr();
    for (; arg<argc; arg++) {
        n=strlen(argv[arg]);
        if (!n || n>=PATHLEN) return ioerr();
        memcpy(path,argv[arg],n+1);
        if (excluded(path)) continue;
        level=0;
        parents[0]=0;
        for (;;) {
            descend=0;
            fd=open(path,O_RDONLY);
            if (fd<0 || fstat(fd,block) ||
                ((block[1]&240)!=128 && (block[1]&240)!=64) ||
                block[4] || block[5]) {
                fprintf(stderr,"pax: cannot archive %s\r\n",path);
                discard_archive();
                return 1;
            }
            /* Keep the unsigned file length as sectors and a tail. */
            blocks=block[3]>>1;
            remain=block[2]+(block[3]&1)*256;
            if ((block[1]&240)==64) {
                blocks=0;
                remain=-1;
                descend=1;
                if ((archive_flags&ONE_FS) && !parents[level]) {
                    i=getdirfsid(path);
                    if (i<0) return ioerr();
                    if (!level) filesystem=i;
                    descend=i==filesystem;
                }
            }
            if (!parents[level]) {
                executable=block[0]&64;
                memset(block,0,512);
                i=0;
                while (path[i]=='/') i++;
                n=strlen(path)-i;
                if (n) memcpy(block,&path[i],n);
                else block[0]='.';
                /* Octal mode, uid, gid, size, and mtime fields. */
                memcpy(&block[100],"0000644\0" "0000000\0" "0000000\0"
                    "00000000000\0" "00000000000\0",48);
                if (executable || remain<0) memcpy(&block[104],"755",3);
                block[156]='0';
                octal=remain;
                if (remain<0) {
                    block[156]='5';
                    octal=0;
                }
                for (i=134; i>=132; i--) {
                    block[i]='0'+(octal&7);
                    octal=octal>>3;
                }
                octal=blocks;
                for (i=131; octal; i--) {
                    block[i]='0'+(octal&7);
                    octal=octal>>3;
                }
                memset(&block[148],' ',8);
                memcpy(&block[257],"ustar",5);
                memcpy(&block[263],"00",2);
                for (i=0; i<512; i++) octal=octal+block[i];
                block[154]=0;
                for (i=153; i>=148; i--) {
                    block[i]='0'+(octal&7);
                    octal=octal>>3;
                }
                for (;;) {
                    if (write_block(block)) return ioerr();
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
            if (descend) {
                i=parents[level];
                if (!i) i=2;
                if (lseek(fd,i,SEEK_SET)<0) return ioerr();
                n=getdirentries(fd,entry,DIRENT_ONE|ENTMAX,&parents[BASEPOS]);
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
                    if (excluded(path)) {
                        path[parents[level+1]]=0;
                        close(fd);
                        continue;
                    }
                    level=level+2;
                    parents[level]=0;
                    close(fd);
                    continue;
                }
            }
            close(fd);
            if (!level) break;
            level=level-2;
            path[parents[level+1]]=0;
        }
    }
    memset(block,0,512);
    if (write_block(block) || write_block(block)) return ioerr();
    if (archive_fd>1 && (close(archive_fd) || rename(archive_temp,archive_path)))
        return ioerr();
    return 0;
}
