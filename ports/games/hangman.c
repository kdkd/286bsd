#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#define WORD_MAX 31
#define MISSES_MAX 6

static int random_state;
static int candidates;
static int echo_input;
static int after_cr;

/* Reservoir sampling keeps only one candidate, even for a large list. */
static int consider(char *saved, char *word, int length, int minimum)
{
    int sample;

    if (length < minimum) return 0;
    if (candidates == 32767) return -1;
    candidates++;
    do {
        random_state = (random_state * 25173 + 13849) & 32767;
        sample = random_state;
    } while (sample >= 32767 - 32767 % candidates);
    if (sample % candidates == 0) {
        word[length] = 0;
        strcpy(saved, word);
    }
    return 0;
}

static int select_word(char *path, char *saved, int minimum)
{
    char buffer[128], word[WORD_MAX + 1], ch;
    int fd, size, i, length = 0, status = 0;

    fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    while ((size = read(fd, buffer, sizeof buffer)) > 0 && !status) {
        for (i = 0; i < size && !status; i++) {
            ch = buffer[i];
            if (ch == '\r' || ch == '\n') {
                status = consider(saved, word, length, minimum);
                length = 0;
            } else if (length >= 0) {
                if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
                if (length == WORD_MAX || ch < 'a' || ch > 'z') length = -1;
                else word[length++] = ch;
            }
        }
    }
    if (size < 0) status = -1;
    if (!status) status = consider(saved, word, length, minimum);
    close(fd);
    return status;
}

/* Return -1 to leave or zero when the input was not a single letter. */
static int read_guess(void)
{
    int ch, guess = 0, finished = 0;

    for (;;) {
        ch = getchar();
        if (ch < 0) {
            if (!guess) return -1;
            break;
        }
        if (after_cr) {
            after_cr = 0;
            if (ch == '\n') continue;
        }
        if (ch == '\r') {
            after_cr = 1;
            break;
        }
        if (ch == '\n') break;
        if (echo_input && ch >= ' ' && ch <= '~') putchar(ch);
        if (ch == ' ' || ch == '\t') continue;
        if (guess) finished = 1;
        guess = ch;
    }
    if (echo_input) putchar('\n');
    if (finished) return 0;
    if (guess == '!') return -1;
    if (guess >= 'A' && guess <= 'Z') guess += 'a' - 'A';
    if (guess < 'a' || guess > 'z') return 0;
    return guess;
}

static int parse_minimum(char *text)
{
    int value = 0, ch;

    while ((ch = *text++)) {
        if (ch < '0' || ch > '9') return 0;
        value = value * 10 + ch - '0';
        if (value > WORD_MAX) return 0;
    }
    return value;
}

static int play(char *word)
{
    char board[WORD_MAX + 1], tried[27];
    int i, guess, hits, count = 0, misses = 0, left = strlen(word);

    for (i = 0; i < left; i++) board[i] = '-';
    board[left] = 0;
    tried[0] = 0;
    puts("Hangman. Enter a letter, or ! to quit.");
    while (left && misses < MISSES_MAX) {
        printf("Word: %s   Misses: %d/6\n", board, misses);
        if (count) printf("Tried: %s\n", tried);
        printf("Guess: ");
        guess = read_guess();
        if (guess < 0) return 0;
        if (!guess) puts("Enter one letter.");
        else if (strchr(tried, guess)) puts("Already tried.");
        else {
            tried[count++] = guess;
            tried[count] = 0;
            hits = 0;
            for (i = 0; word[i]; i++) {
                if (word[i] == guess) {
                    board[i] = guess;
                    hits++;
                }
            }
            if (!hits) misses++;
            left -= hits;
        }
    }
    if (left) printf("The word was %s.\n", word);
    else printf("You guessed %s.\n", word);
    return 0;
}

int main(int argc, char **argv)
{
    char *path = "/usr/share/dict/words", word[WORD_MAX + 1];
    int minimum = 6, option, stamp[4];

    while ((option = getopt(argc, argv, "d:m:")) != -1) {
        if (option == 'd') path = optarg;
        else if (option == 'm') minimum = parse_minimum(optarg);
        else minimum = 0;
        if (!minimum) break;
    }
    if (!minimum || optind != argc) {
        puts("usage: hangman [-d WORDLIST] [-m 1..31]");
        return 2;
    }
    if (gettimeofday(stamp, 0) == 0) random_state = (stamp[0] ^ stamp[1] ^ getpid()) & 32767;
    if (select_word(path, word, minimum) < 0) puts("hangman: cannot read word list");
    else if (!candidates) puts("hangman: no words match the requested length");
    else {
        echo_input = isatty(0);
        return play(word);
    }
    return 1;
}
