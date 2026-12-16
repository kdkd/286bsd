#include "defs.h"
#define extern_
#include "data.h"
#undef extern_
#include "decl.h"

#define MAX_CMDDEFS 8
#define MAX_INCLUDEDIRS 8

char *Include_dirs[MAX_INCLUDEDIRS];
int Include_count;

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

static int valid_definition(char *definition, int define)
{
    int length = 0;
    char *p;

    p = definition;
    if (!isalpha(*p) && *p != '_') return 0;
    while (*p && *p != '=') {
        if (!isalnum(*p) && *p != '_') return 0;
        length++;
        p++;
    }
    return length <= NAMELEN && (define ? strlen(p) <= TEXTLEN : !*p);
}

static int usage(void)
{
    fputs("usage: subc [-D name[=value]] [-U name] [-I dir] [-c module] source.c\n"
          "       subc [-D name[=value]] [-U name] [-I dir] -s module source.c data.s\n"
          "       subc [-E|-M] [-D name[=value]] [-U name] [-I dir] source.c\n", stderr);
    return 2;
}

void dependency(char *path)
{
    char *p;

    for (p = path; *p; p++)
        if (strchr(" \t\r\n#$:\\", *p)) fatal("unsupported character in dependency path");
    fputc(' ', stdout);
    fputs(path, stdout);
}

int main(int argc, char **argv)
{
    FILE *input;
    char *definitions[MAX_CMDDEFS + 1];
    char actions[MAX_CMDDEFS + 1];
    int definition_count = 1;
    int split = 0;
    int arg = 1;
    int failed;
    char *source;
    char *option;
    char *value;
    int length;
    char *data_output = NULL;

    definitions[0] = platform;
    actions[0] = 'D';
    while (arg < argc && argv[arg][0] == '-') {
        option = argv[arg++];
        if (!strcmp(option, "--")) break;
        if (!strcmp(option, "-c") || !strcmp(option, "-s")) {
            if (arg == argc || Module_number || Preprocess) return usage();
            Module_number = module_number(argv[arg++]);
            if (!Module_number) return usage();
            split = option[1] == 's';
        } else if (!strcmp(option, "-E") || !strcmp(option, "-M")) {
            if (Module_number || (Preprocess && Preprocess != option[1])) return usage();
            Preprocess = option[1];
        } else if (option[1] == 'D' || option[1] == 'U' || option[1] == 'I') {
            value = option + 2;
            if (!*value && arg < argc) value = argv[arg++];
            if (!*value) return usage();
            if (option[1] != 'I') {
                if (definition_count > MAX_CMDDEFS ||
                    !valid_definition(value, option[1] == 'D')) return usage();
                actions[definition_count] = option[1];
                definitions[definition_count++] = value;
            } else {
                if (Include_count == MAX_INCLUDEDIRS || strlen(value) >= TEXTLEN) return usage();
                Include_dirs[Include_count++] = value;
            }
        } else {
            return usage();
        }
    }
    if (argc - arg != (split ? 2 : 1)) return usage();
    source = argv[arg++];
    if (split) data_output = argv[arg];
    if (data_output && !strcmp(source, data_output)) {
        fputs("subc: source and data output need distinct paths\n", stderr);
        return 2;
    }
    if (Preprocess == 'M') {
        value = strrchr(source, '/');
        value = value ? value + 1 : source;
        length = strlen(value);
        if (length < 3 || strcmp(value + length - 2, ".c")) return usage();
    }
    input = Preprocess == 'E' && !strcmp(source, "-") ? stdin : fopen(source, "r");
    if (!input) {
        fprintf(stderr, "subc: cannot open %s\n", source);
        return 1;
    }
    if (data_output) {
        Split_data = fopen(data_output, "w");
        if (!Split_data) {
            fprintf(stderr, "subc: cannot write %s\n", data_output);
            fclose(input);
            return 1;
        }
    }
    if (Preprocess == 'M') {
        File = source;
        fwrite(value, 1, length - 2, stdout);
        fputs(".o:", stdout);
        dependency(source);
    }
    program(source, input, stdout, definitions, actions, definition_count);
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
    if ((input != stdin && fclose(input)) || failed || ferror(stdout) || Errors)
        return 1;
    return 0;
}
