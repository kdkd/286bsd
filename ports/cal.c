#include <stdio.h>
#include <sys/time.h>
#include <unistd.h>

static int julian;

static int month_length(int month, int year)
{
    if (month == 2) {
        return 28 + (!(year % 4) && (year < 1752 || year % 100 || !(year % 400)));
    }
    if (month == 4 || month == 6 || month == 9 || month == 11) return 30;
    return 31;
}

static int preceding_days(int month, int year)
{
    int m, days = 0;
    for (m = 1; m < month; m++) days += month_length(m, year);
    return days;
}

static int first_weekday(int month, int year)
{
    int prior = year - 1, first;
    if (year < 1752 || (year == 1752 && month <= 9)) first = 6 + prior + prior / 4;
    else first = 1 + prior + prior / 4 - prior / 100 + prior / 400;
    return (first + preceding_days(month, year)) % 7;
}

static int spaces(int count)
{
    while (count > 0) {
        putchar(' ');
        count--;
    }
    return 0;
}

static int numeric(int value, int width)
{
    if (value >= 1000) putchar('0' + value / 1000);
    if (width == 3 || value >= 100)
        putchar(value >= 100 ? '0' + value / 100 % 10 : ' ');
    if (width >= 2 || value >= 10)
        putchar(value >= 10 ? '0' + value / 10 % 10 : ' ');
    return putchar('0' + value % 10);
}

static int caption(int month, int year, int pad)
{
    char *names = "January  February March    April    May      June     July     August   SeptemberOctober  November December ";
    int offset = (month - 1) * 9, name_length = 9, len, left, i;
    int width = julian ? 27 : 20;
    while (names[offset + name_length - 1] == ' ') name_length--;
    len = name_length;
    if (year) {
        len += 2 + (year >= 10) + (year >= 100) + (year >= 1000);
    }
    left = (width - len) / 2;
    spaces(left);
    for (i = 0; i < name_length; i++) putchar(names[offset + i]);
    if (year) {
        putchar(' ');
        numeric(year, 0);
    }
    if (pad) spaces(width - left - len);
    return 0;
}

static int week_row(int month, int year, int week, int pad)
{
    int start, days, first, last, cell, day, skipped;
    int before = julian ? preceding_days(month, year) : 0;
    int width = julian ? 3 : 2;
    start = first_weekday(month, year);
    days = month_length(month, year);
    skipped = year == 1752 && month == 9;
    if (skipped) days -= 11;
    first = week * 7 - start + 1;
    last = days - first + 1;
    if (last > 7 || pad) last = 7;
    for (cell = 0; cell < last; cell++) {
        if (cell) putchar(' ');
        day = first + cell;
        if (day < 1 || day > days) spaces(width);
        else {
            if (skipped && day >= 3) day += 11;
            numeric(day + before, width);
        }
    }
    return 0;
}

static int show(int month, int year)
{
    int cols = julian ? 2 : 3, first, limit, col, row, weeks = 6;
    first = 1;
    limit = 12;
    if (month) {
        cols = 1;
        first = month;
        limit = month;
        weeks = first_weekday(month, year) + month_length(month, year);
        if (year == 1752 && month == 9) weeks -= 11;
        weeks = (weeks + 6) / 7;
    } else {
        spaces(julian ? 26 : 30);
        numeric(year, 0);
        puts("");
    }
    while (first <= limit) {
        for (col = 0; col < cols; col++) {
            caption(first + col, month ? year : 0, col + 1 != cols);
            if (col + 1 != cols) spaces(2);
        }
        putchar('\n');
        for (col = 0; col < cols; col++) {
            if (col) spaces(2);
            fputs(julian ? " Su  Mo  Tu  We  Th  Fr  Sa" : "Su Mo Tu We Th Fr Sa", stdout);
        }
        putchar('\n');
        for (row = 0; row < weeks; row++) {
            for (col = 0; col < cols; col++) {
                if (col) spaces(2);
                week_row(first + col, year, row, col + 1 != cols);
            }
            putchar('\n');
        }
        first += cols;
        if (first <= limit) putchar('\n');
    }
    return 0;
}

static int number(char *text, int maximum)
{
    int i = 0, value = 0;
    while (text[i] >= '0' && text[i] <= '9' && i < 4) {
        value = value * 10 + text[i] - '0';
        i++;
    }
    if (text[i] || value < 1 || value > maximum) return 0;
    return value;
}

static int usage(void)
{
    fputs("usage: cal [-jy] [[month] year]\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    unsigned char clock[7];
    int full = 0, option, month = 0, year, count;
    while ((option = getopt(argc, argv, "jy")) != -1) {
        if (option == 'y') full = 1;
        else if (option == 'j') julian = 1;
        else return usage();
    }
    count = argc - optind;
    if (!count) {
        if (rtcget(clock)) {
            fputs("cal: cannot read clock\n", stderr);
            return 1;
        }
        if (!full) month = clock[4];
        year = 1900 + clock[6];
    } else {
        if (count > 2) return usage();
        year = number(argv[argc-1], 9999);
        if (!year) return usage();
        if (count == 2) {
            month = number(argv[optind], 12);
            if (!month || full) return usage();
        }
    }
    return show(month, year);
}
