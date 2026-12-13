#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "lua.h"
#include "port.h"

#define INPUT_BYTES 256

/* Read one token or line. A quoted token keeps its spaces and its type. */
static int input(char *text, int line, int *quoted)
{
    int ch = fgetc(stdin), used = 0, quote = 0, invalid = 0;

    if (!line) {
        while (isspace(ch))
            ch = fgetc(stdin);
        if (ch == '\'' || ch == '"') {
            quote = ch;
            ch = fgetc(stdin);
        }
    }
    if (ch == EOF) return 0;
    while (ch != EOF) {
        if ((line && ch == '\n') || (quote && ch == quote) ||
            (!line && !quote && isspace(ch)))
            break;
        if (!ch || used == INPUT_BYTES - 1)
            invalid = 1;
        else
            text[used++] = ch;
        ch = fgetc(stdin);
    }
    if (ferror(stdin) || invalid || (quote && ch == EOF)) return 0;
    if (line && ch == '\n' && used && text[used - 1] == '\r') used--;
    if (!line && !quote && ch != EOF && ungetc(ch, stdin) == EOF) return 0;
    text[used] = 0;
    *quoted = quote;
    return 1;
}

static void lua_read(void)
{
    lua_Object option = lua_getparam(1);
    char text[INPUT_BYTES], *format, *end;
    int line = 0, quoted;
    float number;

    if (option) {
        format = lua_isstring(option) ? lua_getstring(option) : NULL;
        if (!format || (strcmp(format, "*l") && strcmp(format, "s"))) {
            lua_pushnil();
            return;
        }
        line = *format == '*';
    }
    if (!input(text, line, &quoted)) {
        lua_pushnil();
        return;
    }
    if (!option && !quoted) {
        number = lua_strnumber(text, &end);
        if (end != text && !*end) {
            lua_pushnumber(number);
            return;
        }
    }
    lua_pushstring(text);
}

static void lua_write(void)
{
    lua_Object value = lua_getparam(1);
    char *text = "\n";
    size_t length;

    if (value)
        text = lua_isnumber(value) || lua_isstring(value) ? lua_getstring(value) : NULL;
    if (!text || lua_getparam(2)) {
        lua_pushnumber(0);
        return;
    }
    length = strlen(text);
    lua_pushnumber(fwrite(text, 1, length, stdout) == length ? length : 0);
}

int lua_stdio_open(void)
{
    return lua_pushcfunction(lua_read) || lua_storeglobal("read") ||
        lua_pushcfunction(lua_write) || lua_storeglobal("write");
}
