#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int usage(void)
{
    write(2, "usage: comm [-123] LEFT RIGHT\r\n", 31);
    return 2;
}

int failure(void)
{
    write(2, "comm: I/O error or invalid line\r\n", 33);
    return 2;
}

int main(int argc, char **argv)
{
    char line[512];
    int leftfd=0, rightfd=0, left=0, right=0, base, i, n, mask=0;

    if (argc!=3 && argc!=4) return usage();
    if (argc==4) {
        if (argv[1][0]!='-' || !argv[1][1]) return usage();
        for (i=1;argv[1][i];i++) {
            n=argv[1][i]-'1';
            if (n<0 || n>2) return usage();
            mask=mask|(1<<n);
        }
    }
    if (strcmp(argv[argc-2], "-")) leftfd=open(argv[argc-2], O_RDONLY);
    if (strcmp(argv[argc-1], "-")) rightfd=open(argv[argc-1], O_RDONLY);
    if (leftfd<0 || rightfd<0) return failure();
    if (!leftfd && !rightfd) return usage();

    /* A side holds zero before reading, -1 at EOF, or its length plus one. */
    for (;;) {
        for (base=0;base<512;base=base+256) {
            if (!base && left || base && right) continue;
            i=base;
            while (i<base+256) {
                if (base) n=read(rightfd, &line[i], 1);
                else n=read(leftfd, &line[i], 1);
                if (n<0) return failure();
                if (!n || line[i]==10) break;
                if (!line[i]) return failure();
                i++;
            }
            if (i==base+256) {
                i--;
                if (line[i]!=13) return failure();
                if (base) n=read(rightfd, &line[i], 1);
                else n=read(leftfd, &line[i], 1);
                if (n!=1 || line[i]!=10) return failure();
                n=2;            /* The final CR was already removed. */
            }
            if (n==1 && i>base && line[i-1]==13) i--;
            line[i]=0;
            if (!n && i==base) n=-1;
            else n=i-base+1;
            if (base) right=n;
            else left=n;
        }

        if (left<0 && right<0) return 0;
        if (left<0) n=1;
        else if (right<0) n=-1;
        else n=strncmp(&line[0], &line[256], 256);
        i=0;
        base=0;
        if (n<0) {
            n=left-1;
            left=0;
        } else if (n>0) {
            i=1;
            base=256;
            n=right-1;
            right=0;
        } else {
            i=2;
            n=left-1;
            left=0;
            right=0;
        }
        if ((mask>>i)%2) continue;
        for (;i>0;i--) {
            if ((mask>>(i-1))%2==0) putchar(9);
        }
        while (n>0) {
            i=write(1, &line[base], n);
            if (i<1) return failure();
            base=base+i;
            n=n-i;
        }
        putchar(10);
    }
}
