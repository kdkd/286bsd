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
#define PROFILE 3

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

static int body_path(char *name, char *path, int profile)
{
    int len, i;
    char base[20];
    char *part;

    if (profile=='a') {
        strcpy(path,"/spool/286net.ovl");
        return !strcmp(name,"shell_admin_overlay_checksum");
    }
    if (profile=='n') strcpy(path,"/spool/net-obj/");
    else strcpy(path,"/spool/");
    if (!strcmp(name,"shell_image_checksum")) {
        strcat(path,"shell.bin");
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
    strcat(path,part);
    strcat(path,".ovl");
    return 1;
}

static void emit_value(char *name, int value)
{
    fputs(name, stdout);
    fputs(" equ ", stdout);
    printf("%d", value);
    putchar('\n');
}

static int patch_line(char *line, int *layout)
{
    int len, size;
    int result[1];
    char *tail;
    char path[40];

    tail=strchr(line,' ');
    if (tail && !strncmp(line,"shell_",6) && !strncmp(tail," equ ",5)) {
        *tail=0;
        len=strlen(line);
        if (!strcmp(line,"shell_image_bytes")) layout[IMAGE_BYTES]=atoi(&tail[5]);
        if (len>=8 && !strcmp(&line[len-8],"_sectors")) layout[BODY_SECTORS]=atoi(&tail[5]);
        if (body_path(line,path,layout[PROFILE])) {
            size=-1;
            if (layout[PROFILE]=='a') {
                size=layout[BODY_SECTORS]*SECTOR_BYTES;
                line="net_admin_checksum";
            } else if (layout[PROFILE]!='n' && !strcmp(line,"shell_image_checksum")) {
                size=layout[IMAGE_BYTES];
                if (size<=0) return 1;
            }
            if (body_sum(path,layout[BODY_SECTORS],size,result)) {
                fputs("shellcfg: missing or oversized payload: ",stderr);
                fputs(path,stderr);
                fputs("\r\n",stderr);
                return 1;
            }
            emit_value(line, result[0]);
            layout[BODY_SECTORS]=0;
            layout[SUMS_WRITTEN]++;
            return 0;
        }
        *tail=' ';
    }
    if (layout[PROFILE]!='a') puts(line);
    return 0;
}

static int runtime_layout(void)
{
    char *path;
    int fd, size, sectors;
    int result[1];

    path="/spool/net-obj/286net.rt";
    fd=open(path,O_RDONLY);
    if (fd<0) return 1;
    size=lseek(fd,0,SEEK_END);
    close(fd);
    if (size<=0 || size>8192) return 1;
    sectors=(size+SECTOR_BYTES-1)/SECTOR_BYTES;
    if (body_sum(path,sectors,size,result)) return 1;
    emit_value("net_runtime_bytes", size);
    emit_value("net_runtime_checksum", result[0]);
    return 0;
}

int main(int argc, char **argv)
{
    int fd, count, i, used, status;
    int layout[4];
    char block[BODY_BYTES], line[LINE_BYTES];

    layout[PROFILE]=0;
    if (argc==3) {
        if (!strcmp(argv[1],"-a")) layout[PROFILE]='a';
        if (!strcmp(argv[1],"-n")) layout[PROFILE]='n';
    }
    if (argc!=2 && layout[PROFILE]==0) {
        fputs("usage: shellcfg [-a|-n] SHELL-INC\r\n",stderr);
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
    i=12;
    if (layout[PROFILE]=='n') i=11;
    if (layout[PROFILE]=='a') i=1;
    if (status || count<0 || used || layout[SUMS_WRITTEN]!=i) {
        fputs("shellcfg: incomplete shell layout\r\n",stderr);
        return 1;
    }
    if (layout[PROFILE]=='n') return runtime_layout();
    return 0;
}
