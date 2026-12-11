#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    int option;
    int status;

    if (argc < 2) {
        write(2, "usage: getopt optstring [argument ...]\r\n", 40);
        return 1;
    }

    status = 0;
    optind = 2;
    while ((option = getopt(argc, argv, argv[1])) != -1) {
        if (option == '?' || option == ':') {
            status = 1;
            continue;
        }
        printf(" -%c", option);
        if (optarg) printf(" %s", optarg);
    }
    printf(" --");
    while (optind < argc) {
        printf(" %s", argv[optind]);
        optind++;
    }
    puts("");
    return status;
}
