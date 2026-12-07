#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int days(int month, int year)
{
    if (month == 2) {
        if (year % 400 == 0) return 29;
        if (year % 4 == 0 && year % 100 != 0) return 29;
        return 28;
    }
    if (month == 4 || month == 6 || month == 9 || month == 11) return 30;
    return 31;
}

int early(int month)
{
    switch (month) {
    case 1: return fputs("January", stdout);
    case 2: return fputs("February", stdout);
    case 3: return fputs("March", stdout);
    case 4: return fputs("April", stdout);
    case 5: return fputs("May", stdout);
    }
    return fputs("June", stdout);
}

int late(int month)
{
    switch (month) {
    case 7: return fputs("July", stdout);
    case 8: return fputs("August", stdout);
    case 9: return fputs("September", stdout);
    case 10: return fputs("October", stdout);
    case 11: return fputs("November", stdout);
    }
    return fputs("December", stdout);
}

int main(int argc, char **argv)
{
    int month, year, prior, weekday, day, i, ch;
    if (argc != 3) return 1;
    if (strlen(argv[1]) < 1 || strlen(argv[1]) > 2 || strlen(argv[2]) != 4) return 1;
    i = 0;
    while (i < strlen(argv[1])) {
        ch = argv[1][i];
        if (ch < '0' || ch > '9') return 1;
        i = i + 1;
    }
    i = 0;
    while (i < 4) {
        ch = argv[2][i];
        if (ch < '0' || ch > '9') return 1;
        i = i + 1;
    }
    month = atoi(argv[1]);
    year = atoi(argv[2]);
    if (month < 1 || month > 12 || year < 1800) return 1;
    fputs("    ", stdout);
    if (month < 7) early(month);
    else late(month);
    putchar(' ');
    puts(argv[2]);
    puts("Su Mo Tu We Th Fr Sa");

    prior = year - 1;
    weekday = (1 + prior + prior / 4 - prior / 100 + prior / 400) % 7;
    i = 1;
    while (i < month) {
        weekday = (weekday + days(i, year)) % 7;
        i = i + 1;
    }
    i = 0;
    while (i < weekday) {
        fputs("   ", stdout);
        i = i + 1;
    }
    day = 1;
    prior = days(month, year);
    while (day <= prior) {
        if (day < 10) putchar(' ');
        else putchar('0' + day / 10);
        putchar('0' + day % 10);
        weekday = weekday + 1;
        if (weekday == 7 || day == prior) {
            putchar('\n');
            weekday = 0;
        } else putchar(' ');
        day = day + 1;
    }
    return 0;
}
