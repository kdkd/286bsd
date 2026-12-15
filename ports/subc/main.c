#include "defs.h"
#define extern_
#include "data.h"
#undef extern_
#include "decl.h"

void cleanup(void)
{
    /* The caller owns the assembly output on standard output. */
}

static int module_number(char *text)
{
    int number = 0;

    for (; *text; text++) {
        if (*text < '0' || *text > '9' || number > 99) return 0;
        number = number * 10 + *text - '0';
    }
    return number;
}

int main(int argc, char **argv)
{
    FILE *input;
    int failed;
    char *source;
    char platform[] = "__286BSD__=1";

    if (argc == 2) {
        source = argv[1];
    } else if (argc == 4 && !strcmp(argv[1], "-c") && (Module_number = module_number(argv[2]))) {
        source = argv[3];
    } else {
        fputs("usage: subc [-c module] source.c\n", stderr);
        return 2;
    }
    input = fopen(source, "r");
    if (!input) {
        fprintf(stderr, "subc: cannot open %s\n", source);
        return 1;
    }
    program(source, input, stdout, platform);
    failed = ferror(input);
    if (genflush()) {
        fputs("subc: cannot write assembly output\n", stderr);
        failed = 1;
    }
    if (fclose(input) || failed || ferror(stdout) || Errors) return 1;
    return 0;
}
