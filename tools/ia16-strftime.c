#include <errno.h>
#include <langinfo.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define C_DATETIME_FORMAT "%a %b %e %T %Y"
#define C_DATE_FORMAT "%m/%d/%y"
#define C_TIME_FORMAT "%H:%M:%S"
#define C_AMPM_FORMAT "%I:%M:%S %p"

struct output {
    char *next;
    size_t left;
};

static const char *const days[] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};

static const char *const months[] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

char *nl_langinfo(nl_item item)
{
    static const char *const formats[] = {
        "US-ASCII", C_DATETIME_FORMAT, C_DATE_FORMAT, C_TIME_FORMAT, C_AMPM_FORMAT,
        "AM", "PM"
    };
    static const char short_days[][4] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    static const char short_months[][4] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    static const char *const numeric_and_messages[] = {
        ".", "", "^[yY]", "^[nN]", "yes", "no", "", "md"
    };

    if (item >= CODESET && item <= PM_STR) return (char *)formats[item - CODESET];
    if (item >= DAY_1 && item <= DAY_7) return (char *)days[item - DAY_1];
    if (item >= ABDAY_1 && item <= ABDAY_7) return (char *)short_days[item - ABDAY_1];
    if (item >= MON_1 && item <= MON_12) return (char *)months[item - MON_1];
    if (item >= ABMON_1 && item <= ABMON_12) return (char *)short_months[item - ABMON_1];
    if (item >= RADIXCHAR && item <= D_MD_ORDER)
        return (char *)numeric_and_messages[item - RADIXCHAR];
    return "";
}

static int print_text(struct output *out, const char *text, size_t length)
{
    if (length >= out->left) return 0;
    memcpy(out->next, text, length);
    out->next += length;
    out->left -= length;
    return 1;
}

static int print_number(struct output *out, unsigned int value,
    unsigned int width, char pad)
{
    char digits[3 * sizeof(value)];
    char *end = digits + sizeof(digits);
    char *start = end;

    do {
        *--start = '0' + value % 10;
        value /= 10;
    } while (value);
    while ((unsigned int)(end - start) < width) *--start = pad;
    return print_text(out, start, end - start);
}

static int year_days(int year)
{
    return 365 + (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

static int normalize_field(int value, int base, int carry, int *field)
{
    int quotient = value / base;
    int remainder = value % base + carry;

    /* Keep the carry separate from value, which may fill a signed word. */
    quotient += remainder / base;
    remainder %= base;
    if (remainder < 0) {
        remainder += base;
        --quotient;
    }
    *field = remainder;
    return quotient;
}

time_t timegm(struct tm *tm)
{
    static const unsigned int month_start[] = {
        0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334
    };
    const int epoch_leaps = 1969 / 4 - 1969 / 100 + 1969 / 400;
    int second, minute, hour, month, carry, prior_year;
    long year, days;
    unsigned long seconds;
    time_t result;

    carry = normalize_field(tm->tm_sec, 60, 0, &second);
    carry = normalize_field(tm->tm_min, 60, carry, &minute);
    carry = normalize_field(tm->tm_hour, 24, carry, &hour);
    days = (long)tm->tm_mday - 1 + carry;
    year = 1900L + tm->tm_year + normalize_field(tm->tm_mon, 12, 0, &month);

    /* A signed 16-bit day plus the clock carry can move a date under 94 years. */
    if (year < 1800 || year > 2300) goto overflow;
    prior_year = (int)year - 1;
    days += 365L * (prior_year - 1969) +
        (prior_year / 4 - prior_year / 100 + prior_year / 400 - epoch_leaps);
    days += month_start[month];
    if (month > 1 && year_days((int)year) == 366) ++days;

    seconds = 3600UL * hour + 60U * minute + second;
    /* Split the last representable instant into its day and time of day. */
    if (days < 0 || days > 49710L || (days == 49710L && seconds > 23295UL))
        goto overflow;
    /* 86400 is 675 times 128, which fits a word multiply and a shift. */
    result = ((unsigned long)(unsigned int)days * 675U << 7) + seconds;
    gmtime_r(&result, tm);
    return result;

overflow:
    errno = EOVERFLOW;
    return (time_t)-1;
}

time_t mktime(struct tm *tm)
{
    /* Local time on 286BSD is UTC. */
    return timegm(tm);
}

static int iso_week(const struct tm *tm, int *year)
{
    int thursday = tm->tm_yday + 3 - (tm->tm_wday + 6) % 7;

    if (thursday < 0) {
        --*year;
        thursday += year_days(*year);
    } else if (thursday >= year_days(*year)) {
        thursday -= year_days(*year);
        ++*year;
    }
    return thursday / 7 + 1;
}

static int print_zone(struct output *out, const struct tm *tm)
{
    long seconds = tm->tm_gmtoff;
    unsigned int minutes;
    char sign = '+';

    if (tm->tm_isdst < 0) return 1;
    if (seconds < -86399L || seconds > 86399L) return 0;
    if (seconds < 0) {
        sign = '-';
        seconds = -seconds;
    }
    /* Divide bounded words to keep the formatter independent of libgcc. */
    if (seconds >= 60000L) minutes = 1000 + (unsigned int)(seconds - 60000L) / 60;
    else minutes = (unsigned int)seconds / 60;
    return print_text(out, &sign, 1) &&
        print_number(out, minutes / 60, 2, '0') &&
        print_number(out, minutes % 60, 2, '0');
}

static int format_into(struct output *out, const char *format, const struct tm *tm)
{
    const char *text;
    unsigned int value, width;
    int year, week_year, week;
    char code, padding;

    while (*format) {
        code = *format++;
        if (code != '%' || !*format) {
            if (!print_text(out, &code, 1)) return 0;
            continue;
        }
        code = *format++;
        if ((code == 'E' || code == 'O') && *format) code = *format++;
        width = 2;
        padding = '0';
        switch (code) {
        case 'A':
        case 'a':
            if (tm->tm_wday < 0 || tm->tm_wday > 6) return 0;
            text = days[tm->tm_wday];
            if (!print_text(out, text, code == 'a' ? 3 : strlen(text))) return 0;
            continue;
        case 'B':
        case 'b':
        case 'h':
            if (tm->tm_mon < 0 || tm->tm_mon > 11) return 0;
            text = months[tm->tm_mon];
            if (!print_text(out, text, code == 'B' ? strlen(text) : 3)) return 0;
            continue;
        case 'p':
        case 'P':
            text = tm->tm_hour < 12 ? (code == 'p' ? "AM" : "am") :
                (code == 'p' ? "PM" : "pm");
            if (!print_text(out, text, 2)) return 0;
            continue;
        case 'c': text = C_DATETIME_FORMAT; goto composite;
        case 'x':
        case 'D': text = C_DATE_FORMAT; goto composite;
        case 'F': text = "%Y-%m-%d"; goto composite;
        case 'r': text = C_AMPM_FORMAT; goto composite;
        case 'R': text = "%H:%M"; goto composite;
        case 'X':
        case 'T': text = C_TIME_FORMAT; goto composite;
        case 'v': text = "%e-%b-%Y"; goto composite;
        case '+': text = "%a %b %e %T %Z %Y"; goto composite;
        case 'd': value = tm->tm_mday; break;
        case 'e': value = tm->tm_mday; padding = ' '; break;
        case 'H': value = tm->tm_hour; break;
        case 'k': value = tm->tm_hour; padding = ' '; break;
        case 'I':
        case 'l':
            value = tm->tm_hour % 12;
            if (!value) value = 12;
            if (code == 'l') padding = ' ';
            break;
        case 'j': value = tm->tm_yday + 1; width = 3; break;
        case 'm': value = tm->tm_mon + 1; break;
        case 'M': value = tm->tm_min; break;
        case 'S': value = tm->tm_sec; break;
        case 'u': value = tm->tm_wday ? tm->tm_wday : 7; width = 1; break;
        case 'U': value = (tm->tm_yday + 7 - tm->tm_wday) / 7; break;
        case 'w': value = tm->tm_wday; width = 1; break;
        case 'W': value = (tm->tm_yday + 7 - (tm->tm_wday + 6) % 7) / 7; break;
        case 'V':
        case 'G':
        case 'g':
        case 'C':
        case 'y':
        case 'Y':
            if (tm->tm_year < -1899 || tm->tm_year > 8099) return 0;
            year = tm->tm_year + 1900;
            if (code == 'C') { value = year / 100; break; }
            if (code == 'y') { value = year % 100; break; }
            if (code == 'Y') { value = year; width = 4; break; }
            if (tm->tm_yday < 0 || tm->tm_yday >= year_days(year) ||
                tm->tm_wday < 0 || tm->tm_wday > 6) return 0;
            week_year = year;
            week = iso_week(tm, &week_year);
            if (code == 'V') value = week;
            else if (code == 'g') value = week_year % 100;
            else {
                width = 4;
                value = week_year;
            }
            break;
        case 'z':
            if (!print_zone(out, tm)) return 0;
            continue;
        case 'Z':
            if (tm->tm_zone && !print_text(out, tm->tm_zone, strlen(tm->tm_zone)))
                return 0;
            continue;
        case 'n': code = '\n'; goto literal;
        case 't': code = '\t'; goto literal;
        default:
            if (code != '%' && !print_text(out, "%", 1)) return 0;
literal:
            if (!print_text(out, &code, 1)) return 0;
            continue;
        }
        if (!print_number(out, value, width, padding)) return 0;
        continue;
composite:
        if (!format_into(out, text, tm)) return 0;
    }
    return 1;
}

size_t strftime(char *buffer, size_t capacity, const char *format,
    const struct tm *tm)
{
    struct output out;

    if (!capacity) return 0;
    *buffer = 0;
    out.next = buffer;
    out.left = capacity;
    if (!format_into(&out, format, tm)) {
        *buffer = 0;
        return 0;
    }
    *out.next = 0;
    return out.next - buffer;
}

char *asctime_r(const struct tm *tm, char *buffer)
{
    if (strftime(buffer, 26, "%a %b %e %T %Y\n", tm) != 25) return NULL;
    return buffer;
}

char *asctime(const struct tm *tm)
{
    static char buffer[26];
    return asctime_r(tm, buffer);
}

char *ctime_r(const time_t *seconds, char *buffer)
{
    struct tm tm;

    if (!localtime_r(seconds, &tm)) return NULL;
    return asctime_r(&tm, buffer);
}

char *ctime(const time_t *seconds)
{
    const struct tm *tm = localtime(seconds);

    return tm ? asctime(tm) : NULL;
}
