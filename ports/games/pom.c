#include <stdio.h>
#include <sys/time.h>

#define LUNATION 21262
#define SAMPLE 664

static int leap_year(int year)
{
    return !(year % 4) && (year % 100 || !(year % 400));
}

static int month_days(int month, int year)
{
    if (month == 2) return 28 + leap_year(year);
    if (month == 4 || month == 6 || month == 9 || month == 11) return 30;
    return 31;
}

/* Two-minute units keep a mean lunation within a signed 16-bit integer. */
static int advance(int phase, int elapsed)
{
    int until_new = LUNATION - phase;
    if (elapsed >= until_new) return elapsed - until_new;
    return phase + elapsed;
}

static int moon_age(unsigned char *rtc, int year)
{
    int y, m, day = rtc[3] - 1;
    /* Mean phase at 1980-01-01, relative to 2000-01-06 18:14 UTC. */
    int phase = 9229;
    for (y = 1980; y < year; y++) {
        /* Two-minute intervals in a year modulo LUNATION. */
        phase = advance(phase, leap_year(y) ? 8376 : 7656);
    }
    for (m = 1; m < rtc[4]; m++) day += month_days(m, year);
    for (; day > 0; day--) phase = advance(phase, 720);
    return advance(phase, rtc[2] * 30 + rtc[1] / 2);
}

static int illuminated(int age)
{
    /* Samples of 50 * (1 - cos(angle)) over half a revolution. */
    char *table = "\x00\x01\x04\x08\x0f\x16\x1f\x28\x32\x3c\x45\x4e\x55\x5c\x60\x63\x64";
    int elapsed, slot, offset, rise;
    if (age > LUNATION / 2) age = LUNATION - age;
    elapsed = age;
    slot = elapsed / SAMPLE;
    if (slot == 16) return 100;
    offset = elapsed % SAMPLE;
    rise = table[slot + 1] - table[slot];
    return table[slot] + (rise * offset + SAMPLE / 2) / SAMPLE;
}

int main(int argc, char **argv)
{
    unsigned char rtc[7];
    int age;
    int year, percent, waxing;
    if (argc != 1) {
        fputs("usage: pom\n", stderr);
        return 2;
    }
    if (rtcget(rtc)) {
        fputs("pom: cannot read clock\n", stderr);
        return 1;
    }
    year = 1900 + rtc[6];
    if (year < 1980 || rtc[4] < 1 || rtc[4] > 12 || rtc[3] < 1 ||
        rtc[3] > month_days(rtc[4], year) || rtc[2] > 23 || rtc[1] > 59) {
        fputs("pom: invalid clock date\n", stderr);
        return 1;
    }
    age = moon_age(rtc, year);
    percent = illuminated(age);
    waxing = age < LUNATION / 2;
    if (!percent) puts("The Moon is New");
    else if (percent == 100) puts("The Moon is Full");
    else if (percent == 50) puts(waxing ? "The Moon is at the First Quarter" : "The Moon is at the Last Quarter");
    else printf("The Moon is %s %s (%d%% of Full)\n", waxing ? "Waxing" : "Waning",
        percent < 50 ? "Crescent" : "Gibbous", percent);
    return 0;
}
