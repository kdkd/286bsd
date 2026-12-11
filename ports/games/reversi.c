#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { BLACK = 1, WHITE, BORDER };

static char board[100];
static char piece[] = ".XO";
static int directions[] = {-11, -10, -9, -1, 1, 9, 10, 11};
static int echo_input, after_cr;

static void start_board(void)
{
    int square, column, row;

    for (square = 0; square < 100; ++square) {
        column = square % 10;
        row = square / 10;
        if (row == 0 || row == 9 || column == 0 || column == 9)
            board[square] = BORDER;
    }
    board[44] = WHITE;
    board[55] = WHITE;
    board[45] = BLACK;
    board[54] = BLACK;
}

/* Score the rays from an empty square, or flip every bracketed ray. */
static int move(int square, int color, int place)
{
    int i, step, next, opponent = BLACK + WHITE - color, count = 0;

    if (board[square]) return 0;
    for (i = 0; i < 8; ++i) {
        step = directions[i];
        next = square + step;
        while (board[next] == opponent) next += step;
        if (board[next] != color) continue;
        next -= step;
        while (next != square) {
            if (place) board[next] = color;
            ++count;
            next -= step;
        }
    }
    if (place && count) board[square] = color;
    return count;
}

static int mobility(int color)
{
    int square, count = 0;

    for (square = 11; square <= 88; ++square)
        if (move(square, color, 0)) ++count;
    return count;
}

static int position_value(int square)
{
    int row = square / 10, column = square % 10;

    if (row == 1 || row == 8) {
        if (column == 1 || column == 8) return 32;
        if (column == 2 || column == 7) return -8;
        return 5;
    }
    if (column == 1 || column == 8) {
        if (row == 2 || row == 7) return -8;
        return 5;
    }
    if ((row == 2 || row == 7) && (column == 2 || column == 7)) return -16;
    return 0;
}

static int computer_move(int color)
{
    char saved[100];
    int square, count, score, best = 0, best_score = -512;

    memcpy(saved, board, sizeof(board));
    for (square = 11; square <= 88; ++square) {
        count = move(square, color, 1);
        if (!count) continue;
        score = count + position_value(square) - 3 * mobility(BLACK + WHITE - color);
        memcpy(board, saved, sizeof(board));
        if (score > best_score) {
            best = square;
            best_score = score;
        }
    }
    return best;
}

static int discs(int color)
{
    int square, count = 0;

    for (square = 11; square <= 88; ++square)
        if (board[square] == color) ++count;
    return count;
}

static void show_board(void)
{
    int row, column;

    puts("   a b c d e f g h");
    for (row = 1; row <= 8; ++row) {
        printf("%d  ", row);
        for (column = 1; column <= 8; ++column) {
            putchar(piece[(int)board[row * 10 + column]]);
            putchar(' ');
        }
        putchar('\n');
    }
    printf("X %d  O %d\n", discs(BLACK), discs(WHITE));
}

static void show_moves(int color)
{
    int square;

    fputs("Legal moves:", stdout);
    for (square = 11; square <= 88; ++square) {
        if (move(square, color, 0))
            printf(" %c%d", 'a' + square % 10 - 1, square / 10);
    }
    putchar('\n');
}

/* A line holds a coordinate, a request for hints, or a quit command. */
static int read_move(void)
{
    int ch, column = 0, row = 0, count = 0;

    for (;;) {
        ch = getchar();
        if (ch < 0 && !count) {
            putchar('\n');
            return -1;
        }
        if (after_cr) {
            after_cr = 0;
            if (ch == '\n') continue;
        }
        if (ch < 0 || ch == '\n' || ch == '\r') break;
        if (echo_input && ch >= ' ' && ch <= '~') putchar(ch);
        if (ch == ' ' || ch == '\t') continue;
        if (!count) column = ch;
        if (count == 1) row = ch;
        if (count < 3) ++count;
    }
    after_cr = ch == '\r';
    if (column >= 'A' && column <= 'Z') column += 'a' - 'A';
    if (echo_input || (count == 1 && column == 'q')) putchar('\n');
    if (count == 1 && column == 'q') return -1;
    if (count == 1 && column == '?') return -2;
    if (count != 2 || column < 'a' || column > 'h' || row < '1' || row > '8') return 0;
    return (row - '0') * 10 + column - 'a' + 1;
}

int main(int argc, char **argv)
{
    int computer = WHITE, color = BLACK, passes = 0, square, score;

    if (argc == 2 && !strcmp(argv[1], "-w")) computer = BLACK;
    else if (argc == 2 && !strcmp(argv[1], "-2")) computer = 0;
    else if (argc != 1) {
        puts("usage: reversi [-w | -2]");
        return 2;
    }
    echo_input = isatty(0);
    start_board();
    puts("Reversi. Enter a square, ? for legal moves, or q to quit.");
    while (passes < 2) {
        if (!mobility(color)) {
            printf("%c passes.\n", piece[color]);
            ++passes;
        } else {
            passes = 0;
            if (color == computer) {
                square = computer_move(color);
                printf("%c plays %c%d.\n", piece[color], 'a' + square % 10 - 1, square / 10);
                move(square, color, 1);
            } else {
                show_board();
                for (;;) {
                    printf("%c move: ", piece[color]);
                    square = read_move();
                    if (square == -1) return 0;
                    if (square == -2) show_moves(color);
                    else if (square && move(square, color, 1)) break;
                    else puts("Illegal move.");
                }
            }
        }
        color = BLACK + WHITE - color;
    }
    show_board();
    score = discs(BLACK) - discs(WHITE);
    if (!score) puts("Draw.");
    else printf("%c wins.\n", piece[score > 0 ? BLACK : WHITE]);
    return 0;
}
