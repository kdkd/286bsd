#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

static int notify(const char *message)
{
    int length = strlen(message);

    return write(1, message, length) == length;
}

static int usage(void)
{
    fputs("usage: leave [[+]hhmm]\n", stderr);
    return 1;
}

static void remind(int minutes, int advance)
{
    int remaining, repeats;

    close(0);
    sleep(1);
    while (minutes > 10) {
        sleep(300);
        minutes -= 5;
    }
    remaining = minutes * 60 - advance;
    if (remaining >= 300) {
        sleep(remaining - 300);
        if (!notify("\007leave: five minutes remaining.\r\n")) return;
        remaining = 300;
    }
    if (remaining >= 60) {
        sleep(remaining - 60);
        if (!notify("\007leave: one minute remaining.\r\n")) return;
        remaining = 60;
    }
    if (remaining > 0) sleep(remaining);
    for (repeats = 0; repeats < 10; ++repeats) {
        if (!notify("\007Time to leave!\r\n")) return;
        if (repeats < 9) sleep(60);
    }
}

int main(int argc, char **argv)
{
    unsigned char rtc[7];
    char line[16], *input, *end;
    int relative, digits = 0, value = 0, hours, minutes;
    int clock_minute, alarm_minute, delay, pid;

    if (argc > 2) return usage();
    if (argc == 1) {
        notify("When do you have to leave? ");
        input = fgets(line, sizeof(line), stdin);
        if (!input || *input == '\r' || *input == '\n') return 0;
        end = line;
        while (*end && *end != '\r' && *end != '\n') ++end;
        *end = 0;
    } else input = argv[1];
    relative = *input == '+';
    if (relative) ++input;
    while (*input >= '0' && *input <= '9' && digits < 4) {
        value = value * 10 + (*input++ - '0');
        ++digits;
    }
    if (!digits || *input) return usage();
    hours = value / 100;
    minutes = value % 100;
    if (minutes > 59 || (relative ? value > 1200 : hours > 23)) return usage();
    if (rtcget(rtc)) {
        fputs("leave: cannot read the clock\n", stderr);
        return 1;
    }
    clock_minute = rtc[2] * 60 + rtc[1];
    delay = hours * 60 + minutes;
    if (!relative) {
        delay = (delay - clock_minute) % 720;
        if (delay <= 0) delay += 720;
    }
    alarm_minute = (clock_minute + delay) % 1440;

    pid = fork();
    if (pid < 0) {
        fputs("leave: cannot start a reminder worker\n", stderr);
        return 1;
    }
    if (pid == 0) remind(delay, relative ? 0 : rtc[0]);
    else printf("Alarm set for %02d:%02d UTC (pid %d).\n",
        alarm_minute / 60, alarm_minute % 60, pid);
    return 0;
}
