#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char initial[16] = {
    4, 10, 13, 6,
    9, 5, 12, 10,
    12, 5, 9, 10,
    4, 5, 14, 12
};
static const char labels[] = "NESW";
static const int steps[] = {-4, 1, 4, -1};
static char board[16];
static int echo_input, after_cr;

static void show_board(void)
{
    int cell, port, row;

    puts("   1    2    3    4");
    for (row = 0; row < 4; ++row) {
        printf("%c ", 'A' + row);
        for (cell = row * 4; cell < row * 4 + 4; ++cell) {
            putchar(' ');
            for (port = 0; port < 4; ++port)
                putchar(board[cell] & (1 << port) ? labels[port] : '-');
        }
        putchar('\n');
    }
}

/* Follow matched ports from A1, counting open ends along the way. */
static int connected(void)
{
    char queue[16], visited[16];
    int readpos = 0, used = 1, ends = 0, cell, port, next;

    memset(visited, 0, sizeof(visited));
    visited[0] = 1;
    queue[0] = 0;
    while (readpos < used) {
        cell = queue[readpos++];
        for (port = 0; port < 4; ++port) {
            if (!(board[cell] & (1 << port))) continue;
            next = cell + steps[port];
            if (next < 0 || next >= 16 ||
                (port == 1 && cell % 4 == 3) ||
                (port == 3 && cell % 4 == 0) ||
                !(board[next] & (1 << ((port + 2) % 4)))) {
                ++ends;
                continue;
            }
            if (visited[next]) continue;
            visited[next] = 1;
            queue[used++] = next;
        }
    }
    printf("Connected %d/16, open ends %d", used, ends);
    return used == 16 && ends == 0;
}

static int read_move(void)
{
    int ch, row = 0, col = 0, count = 0;

    for (;;) {
        ch = getchar();
        if (after_cr) {
            after_cr = 0;
            if (ch == '\n') continue;
        }
        if (ch < 0 || ch == '\n' || ch == '\r') break;
        if (echo_input && ch >= ' ' && ch <= '~') putchar(ch);
        if (ch == ' ' || ch == '\t') continue;
        if (count == 0) row = ch;
        if (count == 1) col = ch;
        if (count < 3) ++count;
    }
    after_cr = ch == '\r';
    if (echo_input || ch < 0) putchar('\n');
    if (row >= 'A' && row <= 'Z') row += 'a' - 'A';
    if ((ch < 0 && !count) || (count == 1 && row == 'q')) return -1;
    if (count == 1 && row == 'r') return -2;
    if (count != 2 || row < 'a' || row > 'd' || col < '1' || col > '4') return -3;
    return (row - 'a') * 4 + col - '1';
}

int main(void)
{
    int cell, moves = 0, solved;

    echo_input = isatty(0);
    memcpy(board, initial, sizeof(board));
    puts("Connect all tiles to A1 and close every open end.");
    puts("Enter a tile like A1 to turn it clockwise, r to reset, q to quit.");
    for (;;) {
        show_board();
        solved = connected();
        printf(", moves %d\n", moves);
        if (solved) {
            puts("Patchbay complete.");
            return 0;
        }
        do {
            fputs("Tile: ", stdout);
            cell = read_move();
            if (cell == -3) puts("Enter A1 through D4, r, or q.");
        } while (cell == -3);
        if (cell == -1) return 0;
        if (cell == -2) {
            memcpy(board, initial, sizeof(board));
            moves = 0;
        } else {
            board[cell] = ((board[cell] << 1) & 15) | (board[cell] >> 3);
            if (moves < 32767) ++moves;
        }
    }
}
