#include <ctype.h>
#include <stdio.h>
#include <string.h>

enum { PASSWD, GROUP, HOSTS, PROTOCOLS, SERVICES, SHELLS };
static char databases[] = "passwd\0group\0hosts\0protocols\0services\0shells\0";

static char *skip_space(char *text)
{
    while (isspace((unsigned char)*text)) text++;
    return text;
}

static char *digits(char *text)
{
    if (*text == '+') text++;
    while (*text == '0' && text[1]) text++;
    return text;
}

static int same_number(char *field, char *key)
{
    field = digits(field);
    key = digits(key);
    if (!isdigit((unsigned char)*field)) return 0;
    while (isdigit((unsigned char)*field) && *field == *key) {
        field++;
        key++;
    }
    return !*field && !*key;
}

static int same_host(char *field, char *key)
{
    while (*field && tolower((unsigned char)*field) == tolower((unsigned char)*key)) {
        field++;
        key++;
    }
    return *field == *key;
}

static int matches(char *line, char *key, char *protocol, int database)
{
    int colon = database <= GROUP;
    int field = 0, found = 0, protocol_ok = database != SERVICES, delimiter;
    char *word, *slash;

    for (;;) {
        word = line;
        while (*line && (colon ? *line != ':' : !isspace((unsigned char)*line))) line++;
        delimiter = *line;
        *line = 0;
        if (colon) {
            if ((!field && !strcmp(word, key)) ||
                (field == 2 && same_number(word, key))) found = 1;
        } else if (database == SERVICES && field == 1) {
            slash = strchr(word, '/');
            if (slash) {
                *slash = 0;
                if (!protocol || !strcmp(slash + 1, protocol)) protocol_ok = 1;
                if (same_number(word, key)) found = 1;
                *slash = '/';
            }
        } else if (database == PROTOCOLS && field == 1) {
            if (same_number(word, key)) found = 1;
        } else {
            if (database == HOSTS ? same_host(word, key) : !strcmp(word, key)) found = 1;
        }
        *line = delimiter;
        if (!delimiter) return found && protocol_ok;
        line++;
        if (!colon) line = skip_space(line);
        field++;
    }
}

static int lookup(char *path, int database, char *key)
{
    FILE *input = fopen(path, "r");
    char buffer[256];
    char *line, *end, *protocol = 0;
    int result = key ? 2 : 0, ch;

    if (!input) {
        fprintf(stderr, "getent: cannot open %s\n", path);
        return 1;
    }
    if (key && database == SERVICES) {
        protocol = strchr(key, '/');
        if (protocol) *protocol++ = 0;
    }
    while (fgets(buffer, sizeof(buffer), input)) {
        end = buffer + strlen(buffer);
        if (end - buffer == sizeof(buffer) - 1 && end[-1] != '\n') {
            ch = fgetc(input);
            if (ch != '\n' && ch != EOF) { result = 1; break; }
        }
        line = skip_space(buffer);
        if (database >= HOSTS) {
            end = strchr(line, '#');
            if (!end) end = line + strlen(line);
        }
        while (end > line && isspace((unsigned char)end[-1])) end--;
        *end = 0;
        if (!*line || *line == '#') continue;
        if (key && !matches(line, key, protocol, database)) continue;
        if (fputs(line, stdout) < 0 || fputc('\n', stdout) == EOF) { result = 1; break; }
        result = 0;
        if (key) break;
    }
    if (ferror(input)) result = 1;
    if (fclose(input)) result = 1;
    if (protocol) protocol[-1] = '/';
    if (result == 1) fprintf(stderr, "getent: could not process %s\n", path);
    return result;
}

int main(int argc, char **argv)
{
    char path[24], *name = databases;
    int database = 0, arg, result;

    if (argc < 2) {
        fputs("usage: getent database [key ...]\n", stderr);
        return 1;
    }
    while (*name && strcmp(name, argv[1])) {
        name += strlen(name) + 1;
        database++;
    }
    if (!*name) {
        fprintf(stderr, "getent: unknown database: %s\n", argv[1]);
        return 1;
    }
    strcpy(path, "/etc/");
    strcat(path, name);
    if (argc == 2) return lookup(path, database, 0);
    for (arg = 2; arg < argc; arg++) {
        result = lookup(path, database, argv[arg]);
        if (result) return result;
    }
    return 0;
}
