#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

enum { DECK_BYTES = 768, MAX_PAIRS = 32, ANSWER_BYTES = 96 };

static int cards[MAX_PAIRS];
static int after_cr;

static int load_deck(char *path, char *deck)
{
    char *line, *end, *tab;
    int fd, got = 0, used = 0, count = 0;

    fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    while (used < DECK_BYTES) {
        got = read(fd, deck + used, DECK_BYTES - used);
        if (got <= 0) break;
        used += got;
    }
    close(fd);
    if (used == DECK_BYTES || got < 0) return -1;
    deck[used] = 0;
    if ((int)strlen(deck) != used) return -1;
    line = deck;
    while (*line) {
        end = strchr(line, '\n');
        if (end) *end++ = 0;
        else end = deck + used;
        tab = line + strlen(line);
        if (tab > line && tab[-1] == '\r') tab[-1] = 0;
        if (*line && *line != '#') {
            tab = strchr(line, '\t');
            if (!tab || tab == line || !tab[1] || strchr(tab + 1, '\t')) return -1;
            if (count == MAX_PAIRS || tab - line >= ANSWER_BYTES - 1 ||
                strlen(tab + 1) >= ANSWER_BYTES - 1) return -1;
            cards[count++] = line - deck;
        }
        line = end;
    }
    return count;
}

static int read_answer(char *reply)
{
    unsigned char input[1];
    int ch, length = 0;

    for (;;) {
        if (read(0, input, 1) != 1) return -1;
        ch = input[0];
        if (ch == 3 || ch == 4) return -1;
        if (after_cr && ch == '\n') {
            after_cr = 0;
            continue;
        }
        after_cr = ch == '\r';
        if (after_cr || ch == '\n') break;
        if (ch == 8 || ch == 127) {
            if (length) length--;
        } else if (ch >= ' ' && ch <= '~' && length < ANSWER_BYTES - 1) {
            reply[length++] = ch;
        }
    }
    while (length && reply[length - 1] == ' ') length--;
    reply[length] = 0;
    return length;
}

static int same_answer(char *left, char *right)
{
    while (*left && tolower((unsigned char)*left) == tolower((unsigned char)*right)) {
        left++;
        right++;
    }
    return !*left && !*right;
}

static int ask(char *question, char *answer)
{
    char *guess;
    char reply[ANSWER_BYTES];

    puts(question);
    for (;;) {
        fputs("> ", stdout);
        if (read_answer(reply) < 0) return -1;
        guess = reply;
        while (*guess == ' ') guess++;
        if (same_answer(guess, "quit")) return -1;
        if (!*guess || !strcmp(guess, "?")) {
            printf("Answer: %s\n", answer);
            return 0;
        }
        if (same_answer(guess, answer)) {
            puts("Right.");
            return 1;
        }
        puts("Try again or enter ? for the answer.");
    }
}

static int play(char *deck, int count, int reverse)
{
    char *question, *answer, *guess;
    int seed, pick, result, correct = 0, revealed = 0;
#ifdef __286BSD__
    int stamp[4];
#else
    struct timeval stamp;
#endif

    seed = getpid();
#ifdef __286BSD__
    if (gettimeofday(stamp, 0) == 0) seed = (seed ^ stamp[0] ^ stamp[1]) & 32767;
#else
    if (gettimeofday(&stamp, 0) == 0) seed = (seed ^ stamp.tv_sec ^ stamp.tv_usec) & 32767;
#endif
    if (!seed) seed = 1;
    while (count) {
        seed ^= (seed & 1023) << 5;
        seed ^= seed >> 7;
        seed ^= (seed & 2047) << 4;
        pick = seed % count;
        question = deck + cards[pick];
        cards[pick] = cards[--count];
        answer = strchr(question, '\t');
        *answer++ = 0;
        if (reverse) {
            guess = question;
            question = answer;
            answer = guess;
        }
        result = ask(question, answer);
        if (result < 0) break;
        if (result) correct++;
        else revealed++;
    }
    printf("%d correct, %d revealed\n", correct, revealed);
    return 0;
}

int main(int argc, char **argv)
{
    char deck[DECK_BYTES];
    char *path = "/usr/share/games/quiz.db";
    int option, count, reverse;

    while ((option = getopt(argc, argv, "f:")) != -1) {
        if (option != 'f') return 2;
        path = optarg;
    }
    if (optind == argc) {
        puts("Try quiz purpose command or quiz command purpose.");
        puts("Enter ? for the answer or quit to see your score.");
        return 0;
    }
    reverse = !strcmp(argv[optind], "purpose");
    if (argc - optind != 2 || strcmp(argv[optind], reverse ? "purpose" : "command") ||
        strcmp(argv[optind + 1], reverse ? "command" : "purpose")) {
        fputs("usage: quiz [-f FILE] [purpose command | command purpose]\n", stderr);
        return 2;
    }
    count = load_deck(path, deck);
    if (count < 1) {
        fputs("quiz: need a readable deck with 1 to 32 question pairs\n", stderr);
        return 1;
    }
    return play(deck, count, reverse);
}
