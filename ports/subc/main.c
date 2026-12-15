#include "defs.h"
#define extern_
#include "data.h"
#undef extern_
#include "decl.h"

void cleanup(void)
{
    /* The caller owns the assembly output on standard output. */
}

int main(int argc, char **argv)
{
    FILE *input;
    int failed;
    char platform[] = "__286BSD__=1";

    if (argc != 2) {
        fputs("usage: subc source.c\n", stderr);
        return 2;
    }
    input = fopen(argv[1], "r");
    if (!input) {
        perror(argv[1]);
        return 1;
    }
    program(argv[1], input, stdout, platform);
    failed = ferror(input);
    if (fclose(input) || failed || ferror(stdout) || Errors) return 1;
    return 0;
}
