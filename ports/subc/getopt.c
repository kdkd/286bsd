#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

char *optarg;
int opterr = 1;
int optind = 1;
int optopt;
int optreset;

static char *next_option;

int getopt(int argc, char **argv, char *options)
{
    char *arg, *match;
    int quiet = *options == ':';

    optarg = NULL;
    if (!optind) {
        optind = 1;
        optreset = 1;
    }
    if (optreset) {
        next_option = NULL;
        optreset = 0;
    }
    if (!next_option) {
        if (optind >= argc) return -1;
        arg = argv[optind];
        if (*arg != '-') return -1;
        if (!strcmp(arg, "--")) {
            optind++;
            return -1;
        }
        if (arg[1]) next_option = arg + 1;
        else if (strchr(options, '-')) next_option = arg;
        else return -1;
    }

    optopt = *next_option++;
    match = strchr(options + quiet, optopt);
    if (!match || optopt == ':') {
        if (!*next_option) {
            next_option = NULL;
            optind++;
        }
        if (opterr && !quiet)
            fprintf(stderr, "%s: illegal option -%c\n", argv[0], optopt);
        return '?';
    }
    if (match[1] == ':') {
        if (*next_option) optarg = next_option;
        else if (++optind < argc) optarg = argv[optind];
        if (!optarg) {
            next_option = NULL;
            if (quiet) return ':';
            if (opterr)
                fprintf(stderr, "%s: option requires an argument -%c\n", argv[0], optopt);
            return '?';
        }
        next_option = NULL;
        optind++;
    } else if (!*next_option) {
        next_option = NULL;
        optind++;
    }
    return optopt;
}
