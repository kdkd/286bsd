#include "defs.h"
#define extern_
#include "data.h"
#undef extern_
#include "decl.h"

void cleanup(void)
{
    if (Split_data) fclose(Split_data);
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

static char platform[] = "__286BSD__=1";

int main(int argc, char **argv)
{
    FILE *input;
    int failed;
    char *source;

    if (argc == 2) {
        source = argv[1];
    } else if (((argc == 4 && !strcmp(argv[1], "-c")) ||
                (argc == 5 && !strcmp(argv[1], "-s"))) &&
               (Module_number = module_number(argv[2]))) {
        source = argv[3];
    } else {
        fputs("usage: subc [-c module] source.c\n       subc -s module source.c data.s\n", stderr);
        return 2;
    }
    if (argc == 5 && !strcmp(source, argv[4])) {
        fputs("subc: source and data output need distinct paths\n", stderr);
        return 2;
    }
    input = fopen(source, "r");
    if (!input) {
        fprintf(stderr, "subc: cannot open %s\n", source);
        return 1;
    }
    if (argc == 5) {
        Split_data = fopen(argv[4], "w");
        if (!Split_data) {
            fprintf(stderr, "subc: cannot write %s\n", argv[4]);
            fclose(input);
            return 1;
        }
    }
    program(source, input, stdout, platform);
    failed = ferror(input);
    if (genflush()) {
        fputs("subc: cannot write assembly output\n", stderr);
        failed = 1;
    }
    if (Split_data) {
        if (ferror(Split_data)) failed = 1;
        if (fclose(Split_data)) failed = 1;
        Split_data = NULL;
    }
    if (fclose(input) || failed || ferror(stdout) || Errors) return 1;
    return 0;
}
