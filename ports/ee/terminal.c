#include <poll.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <err.h>
#include "curses.h"

/* This terminal layer is distributed under ee's Artistic License. */
struct window {
    unsigned short *cells;
    int rows, cols, top, left, row, col;
    unsigned short style;
};

int LINES, COLS;
static unsigned short *shown;
static char run[80];
static unsigned short terminal_style;

static void terminal(const char *text)
{
    fputs(text, stdout);
}

static void cursor(int row, int col)
{
    char sequence[18];
    snprintf(sequence, sizeof sequence, "\033[%d;%dH", row + 1, col + 1);
    terminal(sequence);
}

int werase(WINDOW *window)
{
    int index;
    for (index = 0; index < window->rows * window->cols; index++)
        window->cells[index] = ' ';
    window->row = window->col = 0;
    return 0;
}

WINDOW *newwin(int rows, int cols, int top, int left)
{
    WINDOW *window;
    if (rows < 1 || cols < 1 || top < 0 || left < 0 ||
        rows > LINES - top || cols > COLS - left)
        errx(1, "cannot create editor window");
    window = malloc(sizeof *window);
    if (!window) errx(1, "cannot allocate editor window");
    window->cells = malloc(rows * cols * sizeof *window->cells);
    if (!window->cells) errx(1, "cannot allocate editor window");
    window->rows = rows;
    window->cols = cols;
    window->top = top;
    window->left = left;
    window->style = 0;
    werase(window);
    return window;
}

void initscr(void)
{
    struct winsize size;
    LINES = 25;
    COLS = 80;
    if (ioctl(0, TIOCGWINSZ, &size) == 0) {
        if (size.ws_row >= 10 && size.ws_row < LINES) LINES = size.ws_row;
        if (size.ws_col >= 40 && size.ws_col < COLS) COLS = size.ws_col;
    }
    shown = calloc(LINES * COLS, sizeof *shown);
    if (!shown) errx(1, "cannot allocate terminal display");
    terminal("\033[0m\033[H\033[2J");
}

int endwin(void)
{
    cursor(LINES - 1, 0);
    terminal("\033[0m\033[K\r\n");
    return 0;
}

int delwin(WINDOW *window)
{
    free(window->cells);
    free(window);
    return 0;
}

int wmove(WINDOW *window, int row, int col)
{
    if (row < 0 || row >= window->rows || col < 0 || col >= window->cols)
        return -1;
    window->row = row;
    window->col = col;
    return 0;
}

int waddch(WINDOW *window, int ch)
{
    if (ch == '\r') {
        window->col = 0;
        return 0;
    }
    if (ch == '\n') window->col = window->cols;
    if (window->col == window->cols) {
        if (window->row == window->rows - 1) return -1;
        window->col = 0;
        window->row++;
    }
    if (ch != '\n')
        window->cells[window->row * window->cols + window->col++] =
            window->style | (unsigned char)ch;
    return 0;
}

int waddstr(WINDOW *window, const char *text)
{
    while (*text) if (waddch(window, *text++) < 0) return -1;
    return 0;
}

int wprintw(WINDOW *window, const char *format, ...)
{
    static char buffer[192];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof buffer, format, args);
    va_end(args);
    return waddstr(window, buffer);
}

static void blank(unsigned short *cells, int count)
{
    while (count--) *cells++ = ' ';
}

int wclrtobot(WINDOW *window)
{
    int offset = window->row * window->cols + window->col;
    blank(window->cells + offset, window->rows * window->cols - offset);
    return 0;
}

int wclrtoeol(WINDOW *window)
{
    blank(window->cells + window->row * window->cols + window->col,
        window->cols - window->col);
    return 0;
}

int wdeleteln(WINDOW *window)
{
    unsigned short *line = window->cells + window->row * window->cols;
    int rest = (window->rows - window->row - 1) * window->cols;
    memmove(line, line + window->cols, rest * sizeof *line);
    blank(line + rest, window->cols);
    return 0;
}

int winsertln(WINDOW *window)
{
    unsigned short *line = window->cells + window->row * window->cols;
    int rest = (window->rows - window->row - 1) * window->cols;
    memmove(line + window->cols, line, rest * sizeof *line);
    blank(line, window->cols);
    return 0;
}

int wstandout(WINDOW *window) { window->style = 0x100; return 0; }
int wstandend(WINDOW *window) { window->style = 0; return 0; }

int wrefresh(WINDOW *window)
{
    int row, col, length;
    unsigned short *want, *have, style;
    for (row = 0; row < window->rows; row++) {
        want = window->cells + row * window->cols;
        have = shown + (row + window->top) * COLS + window->left;
        for (col = 0; col < window->cols; col += length) {
            if (row + window->top == LINES - 1 && col + window->left == COLS - 1) break;
            if (want[col] == have[col]) {
                length = 1;
                continue;
            }
            style = want[col] & 0x100;
            length = 0;
            while (col + length < window->cols &&
                (want[col + length] & 0x100) == style &&
                want[col + length] != have[col + length] &&
                !(row + window->top == LINES - 1 &&
                    col + length + window->left == COLS - 1)) {
                have[col + length] = want[col + length];
                run[length] = want[col + length] & 0xff;
                length++;
            }
            cursor(row + window->top, col + window->left);
            if (style != terminal_style) {
                terminal(style ? "\033[7m" : "\033[0m");
                terminal_style = style;
            }
            fwrite(run, 1, length, stdout);
        }
    }
    if (terminal_style) {
        terminal("\033[0m");
        terminal_style = 0;
    }
    cursor(window->top + window->row, window->left +
        (window->col < window->cols ? window->col : window->cols - 1));
    return 0;
}

int wnoutrefresh(WINDOW *window) { return wrefresh(window); }

int touchwin(WINDOW *window)
{
    int row;
    for (row = 0; row < window->rows; row++)
        memset(shown + (row + window->top) * COLS + window->left, 0,
            window->cols * sizeof *shown);
    return 0;
}

int clearok(WINDOW *window, int yes) { return yes ? touchwin(window) : 0; }

static int next_key(void)
{
    static struct pollfd ready = {0, POLLIN, 0};
    return poll(&ready, 1, 100) > 0 && (ready.revents & POLLIN) ? getchar() : -1;
}

int wgetch(WINDOW *window)
{
    static unsigned char after_cr;
    int ch = getchar(), code;
    (void)window;
    if (after_cr && (ch == '\n' || ch == 0)) ch = getchar();
    after_cr = ch == '\r';
    if (ch != 27) return ch;
    code = next_key();
    if (code != '[' && code != 'O') return ch;
    code = next_key();
    switch (code) {
    case 'A': return KEY_UP;
    case 'B': return KEY_DOWN;
    case 'C': return KEY_RIGHT;
    case 'D': return KEY_LEFT;
    case 'H': return KEY_HOME;
    case 'F': return KEY_END;
    case '3': if (next_key() == '~') return KEY_DC; break;
    case '5': if (next_key() == '~') return KEY_PPAGE; break;
    case '6': if (next_key() == '~') return KEY_NPAGE; break;
    }
    return ch;
}

int ee_access(const char *path, int mode)
{
    int fd = open(path, mode & 2 ? O_WRONLY : O_RDONLY);
    if (fd < 0) return -1;
    close(fd);
    return 0;
}
