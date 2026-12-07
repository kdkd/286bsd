/* Paragraph filling from FreeBSD 2.2.8 fmt, with bounded words.
   Original and notice: /usr/src/freebsd-2.2.8/usr.bin/fmt/fmt.c. */
#include <stdio.h>
#define GOAL 65
#define LIMIT 75
#define WORDSIZ 80

int main(void)
{
    char word[WORDSIZ];
    int len = 0;
    int col = 0;
    int nl = 0;
    int ch = 0;
    int i = 0;
    int next = 0;
    for (;;) {
        ch = getchar();
        if (ch > ' ') {
            if (col > 0 && nl > 1) {
                putchar('\n');
                putchar('\n');
                col = 0;
            }
            nl = 0;
            if (len == WORDSIZ) return 1;
            word[len] = ch;
            len = len + 1;
            continue;
        }
        if (len > 0) {
            if (col > 0) {
                next = col + len + 1;
                if (next > GOAL && next > LIMIT || next > GOAL && next - GOAL > GOAL - col) {
                    putchar('\n');
                    col = 0;
                } else {
                    putchar(' ');
                    col = col + 1;
                }
            }
            i = 0;
            while (i < len) {
                putchar(word[i]);
                i = i + 1;
            }
            col = col + len;
            len = 0;
        }
        if (ch == EOF) break;
        if (ch == '\n' && nl < 2) nl = nl + 1;
    }
    if (col > 0) putchar('\n');
    return 0;
}
