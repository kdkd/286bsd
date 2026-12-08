#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int usage(void)
{
    fputs("usage: comm [-123i] LEFT RIGHT\n", stderr);
    return 2;
}

int failure(void)
{
    fputs("comm: I/O error or invalid line\n", stderr);
    return 2;
}

static int compare_folded(char *left, char *right)
{
    int diff;
    while (*left && *right) {
        diff = tolower(*left & 255) - tolower(*right & 255);
        if (diff) return diff;
        left++;
        right++;
    }
    return (*left & 255) - (*right & 255);
}

int main(int argc, char **argv)
{
    char line[512];
    int leftfd=0, rightfd=0, left=0, right=0, base, i, n, mask=0;
    int arg, fold=0;

    for (arg=1;arg<argc;arg++) {
        if (argv[arg][0]!='-' || !argv[arg][1]) break;
        if (!strcmp(argv[arg], "--")) {
            arg++;
            break;
        }
        for (i=1;argv[arg][i];i++) {
            n=argv[arg][i];
            if (n=='i') fold=1;
            else if (n>='1' && n<='3') mask=mask|(1<<(n-'1'));
            else return usage();
        }
    }
    if (argc-arg!=2) return usage();
    if (strcmp(argv[arg], "-")) leftfd=open(argv[arg], O_RDONLY);
    if (strcmp(argv[arg+1], "-")) rightfd=open(argv[arg+1], O_RDONLY);
    if (leftfd<0 || rightfd<0) return failure();
    if (!leftfd && !rightfd) return usage();

    /* A side holds zero before reading, -1 at EOF, or its length plus one. */
    for (;;) {
        for (base=0;base<512;base=base+256) {
            if ((!base && left) || (base && right)) continue;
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
        else if (fold) n=compare_folded(&line[0], &line[256]);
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
