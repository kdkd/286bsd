#ifndef _SYS_DIRENT_H_
#define _SYS_DIRENT_H_

#define DT_CHR 2
#define DT_DIR 4
#define DT_REG 8
#define MAXNAMLEN 63
#define DIRENT_ONE 0x8000

struct dirent {
    unsigned long d_fileno;
    unsigned short d_reclen;
    unsigned char d_type;
    unsigned char d_namlen;
    char d_name[MAXNAMLEN + 1];
};

int getdirentries(int, char *, int, long *);
int getdirfsid(const char *);

#endif
