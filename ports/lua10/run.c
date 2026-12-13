#include <stdio.h>

#include "lua.h"
#include "port.h"

int main(int argc, char **argv)
{
    int arg;

    if (argc < 2) {
        fputs("usage: lua10 SCRIPT [FUNCTION ...]\n", stderr);
        return 2;
    }
    lua_init_stack();
    lua_init_tables();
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
