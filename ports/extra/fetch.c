#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int usage(void)
{
    fputs("usage: fetch [-s | -o FILE] http://HOST[:PORT][/PATH]\r\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    char *arguments[5];
    /* The low bit selects HEAD. The remaining bits allow four redirects. */
    char *mode="8";
    char *output="-";
    int index=1;

    if (argc==3 && !strcmp(argv[1],"-s")) {
        mode="9";
        index=2;
    } else if (argc==4 && !strcmp(argv[1],"-o")) {
        output=argv[2];
        index=3;
    } else if (argc!=2) return usage();

    arguments[0]="fetch-http";
    arguments[1]=argv[index];
    arguments[2]=mode;
    arguments[3]=output;
    arguments[4]=0;
    execv("/spool/bin/fetch-http", arguments);
    fputs("fetch: cannot start HTTP client\r\n", stderr);
    return 1;
}
