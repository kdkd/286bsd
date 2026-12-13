#include <stdio.h>
#include <string.h>

#include "lua.h"
#include "port.h"

static int cgi(char **argv)
{
    lua_limit(12000);
    if (lua_pushstring(argv[3]) || lua_storeglobal("method") ||
        lua_pushstring(argv[4]) || lua_storeglobal("query"))
        return 1;
    return lua_dofile(argv[2]);
}

int main(int argc, char **argv)
{
    int arg;

    if (argc < 2) {
        fputs("usage: lua10 SCRIPT [FUNCTION ...]\n", stderr);
        return 2;
    }
    lua_init_stack();
    lua_init_tables();
    if (!strcmp(argv[1], "-g")) {
        if (argc != 5) return 2;
        return cgi(argv);
    }
    if (lua_stdio_open()) return 1;
    if (lua_dofile(argv[1]))
        return 1;
    for (arg = 2; arg < argc; arg++) {
        if (lua_call(argv[arg], 0)) {
            fprintf(stderr, "lua: cannot call %s\n", argv[arg]);
            return 1;
        }
    }
    return 0;
}
