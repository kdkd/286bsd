#ifndef LUA286_PORT_H
#define LUA286_PORT_H

#define LUA_NUMBER_TEXT_BYTES 40

float lua_strnumber(const char *, char **);
void lua_number_text(char *, float);
void lua_init_stack(void);
void lua_init_tables(void);
void lua_limit(unsigned);
int lua_stdio_open(void);

#endif
