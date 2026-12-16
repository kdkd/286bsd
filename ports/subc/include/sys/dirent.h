#ifndef _SYS_DIRENT_H_
#define _SYS_DIRENT_H_

#define DT_CHR 2
#define DT_DIR 4
#define DT_REG 8
#define MAXNAMLEN 63
#define DIRENT_ONE 0x8000

struct dirent {
    int d_fileno[2];
    int d_reclen;
    unsigned char d_type;
    unsigned char d_namlen;
    char d_name[MAXNAMLEN + 1];
};

int getdirentries(int fd, void *buffer, int count, int *base);
int getdirfsid(char *path);

#endif
