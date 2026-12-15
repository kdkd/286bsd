#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int show(char *selected, char *name, char *value)
{
    if (!selected) {
        printf("%s: %s\n", name, value);
        return 0;
    }
    if (strcmp(selected, name)) return 0;
    puts(value);
    return 1;
}

static int system_values(char *name)
{
    return show(name, "PATH", "/bin:/sbin:/usr/bin:/usr/sbin") ||
        show(name, "CHAR_BIT", "8") ||
        show(name, "INT_MIN", "-32768") ||
        show(name, "INT_MAX", "32767") ||
        show(name, "UINT_MAX", "65535") ||
        show(name, "ARG_MAX", "160") ||
        show(name, "CLK_TCK", "100") ||
        show(name, "NGROUPS_MAX", "0") ||
        show(name, "OPEN_MAX", "10") ||
        show(name, "_POSIX_VERSION", "undefined");
}

static int is_path_value(char *name)
{
    return !strcmp(name, "LINK_MAX") || !strcmp(name, "NAME_MAX") ||
        !strcmp(name, "PATH_MAX") || !strcmp(name, "PIPE_BUF");
}

static int path_values(char *name)
{
    /* PATH_MAX includes the terminating null. PIPE_BUF is the atomic write limit. */
    return show(name, "LINK_MAX", "1") || show(name, "NAME_MAX", "56") ||
        show(name, "PATH_MAX", "64") || show(name, "PIPE_BUF", "512");
}

static int error(char *message, char *operand)
{
    write(2, "getconf: ", 9);
    write(2, message, strlen(message));
    write(2, operand, strlen(operand));
    write(2, "\r\n", 2);
    return 1;
}

int main(int argc, char **argv)
{
    int info[3];
    char *name;

    if (argc < 2 || argc > 3) {
        error("usage: getconf VARIABLE [PATH] or getconf -a [PATH]", "");
        return 2;
    }
    name = argv[1];
    if (!strcmp(name, "-a")) name = 0;
    if (argc == 3) {
        if (name && !is_path_value(name))
            return error("unknown pathname variable ", name);
        if (stat(argv[2], info)) return error("cannot read ", argv[2]);
        if (!name) system_values(0);
        path_values(name);
        return 0;
    }
    if (!name || system_values(name)) {
        if (!name) system_values(0);
        return 0;
    }
    if (is_path_value(name))
        return error("pathname required for ", name);
    return error("unknown system variable ", name);
}
