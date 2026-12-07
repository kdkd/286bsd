#ifndef _SYS_IOCTL_H_
#define _SYS_IOCTL_H_

#define TIOCGWINSZ 0x7468

struct winsize {
    unsigned short ws_row;
    unsigned short ws_col;
    unsigned short ws_xpixel;
    unsigned short ws_ypixel;
};

int ioctl(int, unsigned int, void *);
#endif
