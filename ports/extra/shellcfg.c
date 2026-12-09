#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define BODY_BYTES 128
#define LINE_BYTES 112
#define SECTOR_BYTES 512
#define IMAGE_BYTES 0
#define BODY_SECTORS 1
#define SUMS_WRITTEN 2
#define ADMIN_ONLY 3
#define CHECKSUM_COUNT 12

static int add_word(int sum, int word)
{
    int top=0;
    /* The kernel rotates the checksum before adding each little-endian word. */
    if (sum&0x8000) top=1;
    return (((sum<<1)|top)+word)&0xffff;
}

static int body_sum(char *path, int sectors, int size, int *result)
{
    int fd, count, i, pos, low, sum, seen;
    unsigned char buf[BODY_BYTES];

    if (sectors<=0) return 1;
    fd=open(path,O_RDONLY);
    if (fd<0) return 1;
    if (size>=0 && (lseek(fd,0,SEEK_END)!=size || lseek(fd,0,SEEK_SET)!=0)) {
        close(fd);
        return 1;
    }
    pos=0;
    low=0;
    sum=0;
    seen=0;
    while (1) {
        count=read(fd,buf,BODY_BYTES);
        if (count<=0) break;
        seen=1;
        for (i=0; i<count; i++) {
            if (!sectors) {
                close(fd);
                return 1;
            }
            if (pos&1) sum=add_word(sum,(buf[i]<<8)|low);
            else low=buf[i];
            pos++;
            if (pos==SECTOR_BYTES) {
                pos=0;
                sectors--;
            }
        }
    }
    close(fd);
    if (!seen || count<0) return 1;
    while (sectors) {
        if (pos&1) {
            sum=add_word(sum,low);
            pos++;
        } else {
            sum=add_word(sum,0);
            pos+=2;
        }
        if (pos==SECTOR_BYTES) {
            pos=0;
            sectors--;
        }
    }
    *result=sum;
    return 0;
}

static int body_path(char *name, char *path)
{
    int len, i;
    char base[20];
    char *part;

    if (!strcmp(name,"shell_image_checksum")) {
        strcpy(path,"/spool/shell.bin");
        return 1;
    }
    len=strlen(name);
    if (len<=23 || len>=43) return 0;
    if (strcmp(&name[len-17],"_overlay_checksum")) return 0;
    len-=23;
    for (i=0; i<len; i++) base[i]=name[i+6];
    base[len]=0;
    part=base;
    if (!strcmp(base,"filter")) part="filters";
    if (!strcmp(base,"assembler")) part="as";
    if (!strcmp(base,"build")) part="make";
    if (!strcmp(base,"cc_library")) part="cc-lib";
    if (!strcmp(base,"as_storage")) part="as-storage";
    strcpy(path,"/spool/");
    strcat(path,part);
    strcat(path,".ovl");
    return 1;
}

static int patch_line(char *line, int *layout)
{
    int len, size;
    int result[1];
    char *tail;
    char path[32];

    tail=strchr(line,' ');
    if (tail && !strncmp(line,"shell_",6) && !strncmp(tail," equ ",5)) {
        *tail=0;
        len=strlen(line);
        if (!strcmp(line,"shell_image_bytes")) layout[IMAGE_BYTES]=atoi(&tail[5]);
        if (len>=8 && !strcmp(&line[len-8],"_sectors")) layout[BODY_SECTORS]=atoi(&tail[5]);
        if (layout[ADMIN_ONLY] && !strcmp(line,"shell_admin_overlay_checksum")) {
            size=layout[BODY_SECTORS]*SECTOR_BYTES;
            if (body_sum("/spool/286net.ovl",layout[BODY_SECTORS],size,result)) {
                fputs("shellcfg: missing or wrong-sized /spool/286net.ovl\r\n",stderr);
                return 1;
            }
            printf("net_admin_checksum equ %d\n",result[0]);
            layout[SUMS_WRITTEN]++;
        } else if (!layout[ADMIN_ONLY] && body_path(line,path)) {
            size=-1;
            if (!strcmp(line,"shell_image_checksum")) {
                size=layout[IMAGE_BYTES];
                if (size<=0) return 1;
            }
            if (body_sum(path,layout[BODY_SECTORS],size,result)) {
                fputs("shellcfg: missing or oversized payload: ",stderr);
                fputs(path,stderr);
                fputs("\r\n",stderr);
                return 1;
            }
            printf("%s equ %d\n",line,result[0]);
            layout[BODY_SECTORS]=0;
            layout[SUMS_WRITTEN]++;
            return 0;
        }
        *tail=' ';
    }
    if (!layout[ADMIN_ONLY]) puts(line);
    return 0;
}

int main(int argc, char **argv)
{
    int fd, count, i, used, status;
    int layout[4];
    char block[BODY_BYTES], line[LINE_BYTES];

    layout[ADMIN_ONLY]=argc==3 && !strcmp(argv[1],"-a");
    if (argc!=2 && !layout[ADMIN_ONLY]) {
        fputs("usage: shellcfg [-a] SHELL-INC\r\n",stderr);
        return 1;
    }
    fd=open(argv[argc-1],O_RDONLY);
    if (fd<0) return 1;
    used=0;
    status=0;
    layout[IMAGE_BYTES]=-1;
    layout[BODY_SECTORS]=0;
    layout[SUMS_WRITTEN]=0;
    while (!status) {
        count=read(fd,block,BODY_BYTES);
        if (count<=0) break;
        for (i=0; i<count; i++) {
            if (block[i]=='\n') {
                if (used && line[used-1]=='\r') used--;
                line[used]=0;
                status=patch_line(line,layout);
                if (status) break;
                used=0;
            } else {
                if (used==LINE_BYTES-1) {
                    status=1;
                    break;
                }
                line[used++]=block[i];
            }
        }
    }
    close(fd);
    i=CHECKSUM_COUNT;
    if (layout[ADMIN_ONLY]) i=1;
    if (status || count<0 || used || layout[SUMS_WRITTEN]!=i) {
        fputs("shellcfg: incomplete shell layout\r\n",stderr);
        return 1;
    }
    return 0;
}
