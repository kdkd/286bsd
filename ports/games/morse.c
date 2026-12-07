#include <ctype.h>
#include <stdio.h>
#include <unistd.h>

static int symbols;
static int token = 1, line_used, gap, have_output, after_cr;

static char *morse_tree(void)
{
    /* Start at index 1. A dot takes child 2*n and a dash takes 2*n+1. */
    return "  "
           "ET"
           "IANM"
           "SURWDKGO"
           "HVF L PJBXCYZQ  "
           "54 3   2  +    16=/   ( 7   8 90"
           "            ?     \"  .    @   '  -           )     ,    :       ";
}

static void encode(int ch)
{
    int code, bit;
    char *tree = morse_tree();

    if (isspace(ch)) {
        putchar('\n');
        return;
    }
    ch = toupper(ch);
    for (code = 2; code < 128; code++) {
        if (tree[code] == ch) break;
    }
    if (code == 128) return;

    /* Remove the leading root bit before printing the path. */
    bit = 64;
    while (!(code & bit)) bit = bit >> 1;
    if (symbols) putchar(' ');
    for (bit = bit >> 1; bit; bit = bit >> 1) {
        if (symbols) putchar((code & bit) ? '-' : '.');
        else if (code & bit) fputs(" dah", stdout);
        else if (bit == 1) fputs(" dit", stdout);
        else fputs(" di", stdout);
    }
    putchar('\n');
}

static void end_token(void)
{
    int ch = '?';
    char *tree = morse_tree();

    if (token == 1) return;
    if (token > 1 && tree[token] != ' ') ch = tolower(tree[token]);
    if (gap && have_output) putchar(' ');
    putchar(ch);
    token = 1;
    line_used = 1;
    have_output = 1;
    gap = 0;
}

static void decode(int ch)
{
    if (isspace(ch) || ch == '/') {
        end_token();
        if (ch == '/' || ((ch == '\n' || ch == '\r') && !line_used)) gap = 1;
        if (ch == '\n' || ch == '\r') line_used = 0;
    } else if (token > 0 && token < 64 && (ch == '.' || ch == '-')) {
        token = token * 2 + (ch == '-');
    } else {
        token = 0;
    }
}

static void consume(int ch, int reverse)
{
    if (after_cr && ch == '\n') {
        after_cr = 0;
        return;
    }
    after_cr = (ch == '\r');
    if (reverse) decode(ch);
    else encode(ch);
}

int main(int argc, char **argv)
{
    int reverse = 0, ch, i;
    char *arg;

    while ((ch = getopt(argc, argv, "rs")) != -1) {
        if (ch == 'r') reverse = 1;
        else if (ch == 's') symbols = 1;
        else break;
    }
    if (ch != -1 || (reverse && symbols)) {
        fputs("usage: morse [-r | -s] [string ...]\n", stderr);
        return 1;
    }
    if (optind == argc) {
        while ((ch = getchar()) != EOF) consume(ch, reverse);
    } else {
        for (i = optind; i < argc; i++) {
            if (i != optind) consume(' ', reverse);
            arg = argv[i];
            while ((ch = *arg++)) consume(ch, reverse);
        }
    }
    if (reverse) {
        end_token();
        putchar('\n');
    }
    return 0;
}
