#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char script[64];
    int size;

    if (argc != 4 || strcmp(argv[1], "-g")) return 2;
    size = snprintf(script, sizeof(script), "%s.lua", argv[0]);
    if (size < 0 || size >= sizeof(script)) return 2;
    execl("/spool/bin/lua10", "lua10", "-g", script, argv[2], argv[3], 0);
    execl("/usr/local/bin/lua10", "lua10", "-g", script, argv[2], argv[3], 0);
    return 1;
}
