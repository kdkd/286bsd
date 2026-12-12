#include <ctype.h>
#include <stdio.h>
#include <sys/time.h>
#include <unistd.h>

static int deck[13], human[13], cpu[13];
static char ranks[] = "A23456789TJQK";
/* Keep scalar state in one file-scope slot for the native compiler. */
enum { REMAIN, SEED, EXPERT, ECHO_KEYS, AFTER_CR, LAST_ASKED };
static int game[6];

static int chance(int count)
{
    int result, limit = 32767 - 32767 % count;

    do {
        game[SEED] = game[SEED] ^ ((game[SEED] & 1023) << 5);
        game[SEED] = game[SEED] ^ (game[SEED] >> 7);
        game[SEED] = game[SEED] ^ ((game[SEED] & 2047) << 4);
        result = game[SEED] - 1;
    } while (result >= limit);
    return result % count;
}

static void rank(int number)
{
    if (number == 9) printf("10");
    else putchar(ranks[number]);
}

static int draw(int *hand)
{
    int number, pick;

    if (!game[REMAIN]) return -1;
    pick = chance(game[REMAIN]);
    for (number = 0; pick >= deck[number]; number++) pick -= deck[number];
    deck[number]--;
    game[REMAIN]--;
    hand[number]++;
    return number;
}

static int books(int *hand)
{
    int number, total = 0;

    for (number = 0; number < 13; number++) if (hand[number] == 4) total++;
    return total;
}

static int askable(int *hand, int number)
{
    return hand[number] > 0 && hand[number] < 4;
}

static int choose(void)
{
    int i, options[13], length = 0;

    if (game[EXPERT] && game[LAST_ASKED] >= 0 && askable(cpu, game[LAST_ASKED])) return game[LAST_ASKED];
    for (i = 0; i < 13; i++) if (askable(cpu, i)) options[length++] = i;
    if (!length) return -1;
    return options[chance(length)];
}

/* Read one rank or a command from a serial, VGA or Telnet terminal. */
static int read_choice(void)
{
    int ch, length = 0;
    char reply[4];

    for (;;) {
        ch = getchar();
        if (ch == EOF) {
            putchar('\n');
            return -1;
        }
        if (game[AFTER_CR]) {
            game[AFTER_CR] = 0;
            if (ch == '\n') continue;
        }
        if (ch == '\r' || ch == '\n') {
            game[AFTER_CR] = ch == '\r';
            break;
        }
        if (game[ECHO_KEYS] && ch >= ' ' && ch <= '~') putchar(ch);
        if (ch == ' ' || ch == '\t') continue;
        if (length < 4) reply[length] = toupper(ch);
        if (length < 5) length++;
    }
    putchar('\n');
    if (!length) return -2;
    if (length == 4 && reply[0] == 'Q' && reply[1] == 'U' &&
        reply[2] == 'I' && reply[3] == 'T') return -1;
    if (length == 1 && reply[0] == '!') return -1;
    if (length == 1 && reply[0] == 'P') return -3;
    if (length == 2 && reply[0] == '1' && reply[1] == '0') return 9;
    if (length != 1) return -4;
    for (ch = 0; ch < 13; ch++) if (ranks[ch] == reply[0]) return ch;
    return -4;
}

static int request(void)
{
    int i, count, number;

    printf("\nYour cards:");
    for (i = 0; i < 13; i++) {
        if (human[i] == 4) continue;
        for (count = 0; count < human[i]; count++) {
            putchar(' ');
            rank(i);
        }
    }
    printf("\nBooks: you %d, me %d.\n", books(human), books(cpu));
    for (;;) {
        printf("Rank to request: ");
        number = read_choice();
        if (number == -1) return -1;
        if (number == -2) printf("%d cards left in the pool.\n", game[REMAIN]);
        else if (number == -3) {
            game[EXPERT] = 1;
            puts("Entering pro mode.");
        } else if (number >= 0 && askable(human, number)) return number;
        else puts("Choose a rank you hold.");
    }
}

static int turn(int your_turn, int *hand, int *other)
{
    int number, picked;

    if (your_turn) {
        number = request();
        if (number < 0) return -1;
        game[LAST_ASKED] = number;
    } else {
        number = choose();
        if (number < 0) return -1;
        printf("\nComputer requests: ");
        rank(number);
        putchar('\n');
    }
    if (other[number]) {
        hand[number] = hand[number] + other[number];
        other[number] = 0;
        puts(your_turn ? "Take the cards." : "I take your cards.");
        return 1;
    }
    puts(your_turn ? "Go fish!" : "I go fish.");
    picked = draw(hand);
    if (picked >= 0 && your_turn) {
        printf("You drew: ");
        rank(picked);
        putchar('\n');
    }
    if (picked == number) puts(your_turn ? "You get another turn." : "I get another turn.");
    return picked == number;
}

int main(int argc, char **argv)
{
    int i, yours, repeat, *hand, *other, now[4];

    if (argc == 2 && argv[1][0] == '-' && argv[1][1] == 'p' && !argv[1][2]) game[EXPERT] = 1;
    else if (argc != 1) {
        fputs("usage: fish [-p]\n", stderr);
        return 1;
    }
    game[SEED] = getpid() & 32767;
    if (gettimeofday(now, 0) == 0) game[SEED] = (game[SEED] ^ now[0] ^ now[2]) & 32767;
    if (!game[SEED]) game[SEED] = 1;
    game[ECHO_KEYS] = isatty(0);
    game[REMAIN] = 52;
    game[LAST_ASKED] = -1;
    for (i = 0; i < 13; i++) deck[i] = 4;
    for (i = 0; i < 7; i++) {
        draw(human);
        draw(cpu);
    }
    puts("Go Fish. Enter a rank or quit.");
    yours = chance(2);
    while (books(human) + books(cpu) < 13) {
        hand = yours ? human : cpu;
        other = yours ? cpu : human;
        i = 0;
        while (i < 13 && !askable(hand, i)) i++;
        if (i == 13 && draw(hand) < 0) break;
        repeat = turn(yours, hand, other);
        if (repeat < 0) return 0;
        if (!repeat) yours = !yours;
    }
    printf("Final books: you %d, me %d.\n", books(human), books(cpu));
    puts(books(human) > books(cpu) ? "You win!" : "I win!");
    return 0;
}
