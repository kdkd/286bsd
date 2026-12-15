#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int check(const char *pattern, int flags, const char *text,
                 int expected, long start, long end)
{
    regex_t expression;
    regmatch_t match[3];
    char error[80];
    int code = regcomp(&expression, pattern, flags);
    if (code) {
        regerror(code, &expression, error, sizeof(error));
        printf("compile %d: %s\n", code, error);
        return 1;
    }
    code = regexec(&expression, text, 3, match, 0);
    regfree(&expression);
    if (code != expected || (code == 0 &&
          (match[0].rm_so != start || match[0].rm_eo != end))) {
        printf("match %d: %ld %ld\n", code, match[0].rm_so, match[0].rm_eo);
        return 1;
    }
    return 0;
}

int main(void)
{
    regex_t expression;
    regmatch_t match[3];
    unsigned char error[5];
    char message[32];
    int code;
    char line[96];
    if (regcomp(&expression, "^([[:alpha:]]+)-([0-9]+)$", REG_EXTENDED | REG_ICASE))
        return 1;
    code = regexec(&expression, "MiXeD-286", 3, match, 0);
    if (code || expression.re_nsub != 2 ||
        match[1].rm_so != 0 || match[1].rm_eo != 5 ||
        match[2].rm_so != 6 || match[2].rm_eo != 9)
        return 2;
    regfree(&expression);
    if (check("^\\([a-z]*\\) \\1$", REG_BASIC, "bsd bsd", 0, 0, 7) ||
        check("^\\([a-z]*\\) \\1$", REG_BASIC, "bsd unix", REG_NOMATCH, 0, 0) ||
        check("^at.$", REG_EXTENDED | REG_NEWLINE, "pc\nat2\nxt", 0, 3, 6))
        return 3;
    if (check("abcdefghijklmnopqrstuvw[xz]yz", REG_EXTENDED,
              "_abcdefghijklmnopqrstuvwx yz", REG_NOMATCH, 0, 0) ||
        check("abcdefghijklmnopqrstuvw[xz]yz", REG_EXTENDED,
              "_abcdefghijklmnopqrstuvwxyz", 0, 1, 27) ||
        check("abcdefghijk(lmnop|xyz)qrstuvwxyz[1234]ABCD()", REG_EXTENDED,
              "_abcdefghijklmnopqrstuvwxyz2ABCD", 0, 1, 32))
        return 4;
    code = regcomp(&expression, "[abc", REG_EXTENDED);
    if (code != REG_EBRACK || regerror(code, &expression, (char *)error, sizeof(error)) <= sizeof(error) ||
        error[sizeof(error) - 1] != 0)
        return 5;
    regerror(code | REG_ITOA, &expression, message, sizeof(message));
    if (strcmp(message, "REG_EBRACK"))
        return 6;
    if (regcomp(&expression, "ab", REG_EXTENDED))
        return 7;
    match[0].rm_so = 2;
    match[0].rm_eo = 5;
    code = regexec(&expression, "x\0abz", 3, match, REG_STARTEND);
    if (code || match[0].rm_so != 2 || match[0].rm_eo != 4)
        return 8;
    match[0].rm_so = -1;
    match[0].rm_eo = 4;
    if (regexec(&expression, "x\0abz", 3, match, REG_STARTEND) != REG_INVARG)
        return 9;
    regfree(&expression);
    if (check("^a{2,4}b$", REG_EXTENDED, "aaaab", 0, 0, 5) ||
        check("^a{2,4}b$", REG_EXTENDED, "ab", REG_NOMATCH, 0, 0))
        return 10;
    if (regcomp(&expression, "(a{255}){255}", REG_EXTENDED) != REG_ESPACE)
        return 11;
    if (regcomp(&expression, "^\\(a*\\)\\1$", REG_BASIC))
        return 12;
    memset(line, 'a', 94);
    line[94] = 0;
    code = regexec(&expression, line, 3, match, 0);
    regfree(&expression);
    if (code != REG_ESPACE)
        return 13;
    memset(line, '(', 40);
    line[40] = 'x';
    memset(line + 41, ')', 40);
    line[81] = 0;
    if (regcomp(&expression, line, REG_EXTENDED) != REG_ESPACE)
        return 14;
    puts("BSD regex passed");
    return 0;
}
