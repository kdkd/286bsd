#include <fcntl.h>
#include <stdio.h>
#include <sys/time.h>
#include <unistd.h>

enum { INPUT_BYTES = 128, ENTRY_BYTES = 192 };

static char input[INPUT_BYTES];
static int cursor, available;

static int month_days(int month, int year)
{
    if (month == 2) return 28 + (!(year % 4) && (year % 100 || !(year % 400)));
    if (month == 4 || month == 6 || month == 9 || month == 11) return 30;
    return 31;
}

static int number(char *text, int *position, int limit)
{
    int i = *position, value = 0, digit;
    if (text[i] < '0' || text[i] > '9') return -1;
    while (text[i] >= '0' && text[i] <= '9') {
        digit = text[i] - '0';
        if (value > limit / 10 || (value == limit / 10 && digit > limit % 10)) return -1;
        value = value * 10 + digit;
        i++;
    }
    *position = i;
    return value;
}

static int test_date(char *text, int *date)
{
    int at[1];
    at[0] = 0;
    date[2] = number(text, at, 31);
    if (text[at[0]] == '.') {
        at[0]++;
        date[1] = number(text, at, 12);
        if (text[at[0]] == '.') {
            at[0]++;
            date[0] = number(text, at, 9999);
        }
    }
    return !text[at[0]] && date[0] >= 1 && date[1] >= 1 &&
        date[2] >= 1 && date[2] <= month_days(date[1], date[0]);
}

static int day_option(char *text)
{
    int at[1];
    int value;
    at[0] = 0;
    value = number(text, at, 31);
    if (text[at[0]]) return -1;
    return value;
}

static int weekday(int *date)
{
    int y = date[0] - 1, n, m;
    n = (y + y / 4 - y / 100 + y / 400 + date[2]) % 7;
    for (m = 1; m < date[1]; m++) n = (n + month_days(m, date[0])) % 7;
    return n;
}

static int build_window(int *keys, int *date, int before, int after)
{
    int year = date[0], month = date[1], day = date[2], n;
    for (n = 0; n < before; n++) {
        day--;
        if (!day) {
            month--;
            if (!month) {
                year--;
                month = 12;
            }
            day = month_days(month, year);
        }
    }
    for (n = 0; n <= before + after; n++) {
        keys[n] = month * 32 + day;
        day++;
        if (day > month_days(month, year)) {
            day = 1;
            month++;
            if (month == 13) {
                year++;
                month = 1;
            }
        }
    }
    return n;
}

static int read_entry(int fd, char *line)
{
    int len = 0, n, ch, too_long = 0;

    for (;;) {
        if (cursor == available) {
            n = read(fd, input, INPUT_BYTES);
            if (n <= 0) break;
            cursor = 0;
            available = n;
        }
        ch = input[cursor++];
        if (ch == '\n') {
            n = 1;
            break;
        }
        if (len == ENTRY_BYTES - 1 || !ch) too_long = 1;
        else line[len++] = ch;
    }
    if (n < 0) return -1;
    if (too_long) {
        line[0] = 0;
        return 1;
    }
    if (len && line[len-1] == '\r') len--;
    line[len] = 0;
    return n || len ? len + 1 : 0;
}

static int entry_key(char *line)
{
    int at[1];
    int month, day;
    at[0] = 0;
    month = number(line, at, 12);
    if (month < 1 || line[at[0]] != '/') return 0;
    at[0]++;
    day = number(line, at, 31);
    if (day < 1 || line[at[0]] != '\t') return 0;
    return month * 32 + day;
}

static int print_entry(char *line, int length)
{
    int at = 0, written;

    line[length - 1] = '\n';
    while (at < length) {
        written = write(1, line + at, length - at);
        if (written <= 0) return -1;
        at += written;
    }
    return 0;
}

int main(int argc, char **argv)
{
    unsigned char rtc[7];
    char line[ENTRY_BYTES];
    char *file = "calendar", *override = 0;
    int date[3];
    int keys[63];
    int option, before = 0, after = -1, fd, n, count, i, key, match = 0;

    while ((option = getopt(argc, argv, "A:B:f:t:")) != -1) {
        if (option == 'f') file = optarg;
        else if (option == 't') override = optarg;
        else if (option == 'A' || option == 'B') {
            n = day_option(optarg);
            if (n < 0) return 2;
            if (option == 'A') after = n;
            else before = n;
        } else return 2;
    }
    if (optind != argc) {
        fputs("usage: calendar [-A days] [-B days] [-f file] [-t date]\n", stderr);
        return 2;
    }
    if (rtcget(rtc)) {
        fputs("calendar: cannot read clock\n", stderr);
        return 1;
    }
    date[0] = 1900 + rtc[6];
    date[1] = rtc[4];
    date[2] = rtc[3];
    if (override && !test_date(override, date)) {
        fputs("calendar: invalid date\n", stderr);
        return 2;
    }
    if (after < 0) after = (weekday(date) == 5) ? 3 : 1;
    count = build_window(keys, date, before, after);
    fd = 0;
    if (file[0] != '-' || file[1]) fd = open(file, O_RDONLY);
    if (fd < 0) {
        fputs("calendar: cannot open input\n", stderr);
        return 1;
    }
    while ((n = read_entry(fd, line)) > 0) {
        if (line[0] != '\t') {
            key = entry_key(line);
            i = 0;
            while (i < count && key != keys[i]) i++;
            match = i < count;
        }
        if (match && print_entry(line, n)) {
            n = -1;
            break;
        }
    }
    close(fd);
    return n < 0;
}
