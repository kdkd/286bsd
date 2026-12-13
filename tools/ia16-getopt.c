#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern unsigned int __getopt_scan;

static struct {
    char *const *argv;
    int argc;
    int next;
    int first_operand;
    int after_operands;
    int ended;
} scan;

static void reverse(char **first, char **last)
{
    char *saved;

    while (first < last) {
        --last;
        saved = *first;
        *first++ = *last;
        *last = saved;
    }
}

/* Keep the order of both runs when moving scanned options before operands. */
static void move_options(char **argv)
{
    reverse(argv + scan.first_operand, argv + scan.after_operands);
    reverse(argv + scan.after_operands, argv + optind);
    reverse(argv + scan.first_operand, argv + optind);
    scan.first_operand += optind - scan.after_operands;
    scan.after_operands = optind;
}

static int is_operand(const char *argument)
{
    return argument[0] != '-' || argument[1] == 0;
}

static int option_error(const char *argument, const char *message,
    int quiet, int status, int value)
{
    optopt = value;
    if (!quiet && opterr) {
        fputs("getopt: ", stderr);
        fputs(message, stderr);
        fputs(argument, stderr);
        fputs("\n", stderr);
    }
    return status;
}

static int long_option(int argc, char *const argv[], const char *name,
    const struct option *options, int *index, int quiet, int short_fallback)
{
    const struct option *option, *match = NULL;
    const char *value;
    const char *argument = argv[optind];
    size_t length;
    int ambiguous = 0, id;

    value = strchr(name, '=');
    length = value ? (size_t)(value - name) : strlen(name);
    if (options && length) {
        for (option = options; option->name; ++option) {
            if (strncmp(option->name, name, length)) continue;
            if (!option->name[length]) {
                match = option;
                ambiguous = 0;
                break;
            }
            if (match) ambiguous = 1;
            else match = option;
        }
    }
    if (!match && short_fallback) return 0;
    ++optind;
    if (!match || ambiguous)
        return option_error(argument, ambiguous ? "ambiguous option " :
            "unknown option ", quiet, '?', 0);
    id = match->flag ? 0 : match->val;
    if (value) {
        if (match->has_arg == no_argument)
            return option_error(argument, "option takes no argument ",
                quiet, '?', id);
        optarg = (char *)value + 1;
    } else if (match->has_arg == required_argument) {
        if (optind >= argc)
            return option_error(argument, "argument required for ",
                quiet, quiet ? ':' : '?', id);
        optarg = argv[optind++];
    }
    if (index) *index = match - options;
    if (match->flag) *match->flag = match->val;
    return id;
}

static int next_option(int argc, char *const argv[], const char *shorts,
    const struct option *options, int *index, int long_only)
{
    const char *arg, *short_option;
    int return_operands, permute, quiet, status, previous;
    unsigned int position;

    optarg = NULL;
    return_operands = *shorts == '-';
    permute = *shorts != '+' && !return_operands && !getenv("POSIXLY_CORRECT");
    if (*shorts == '+' || return_operands) ++shorts;
    quiet = *shorts == ':';
    if (scan.ended) return -1;

    if (!__getopt_scan && permute) {
        if (scan.first_operand != scan.after_operands)
            move_options((char **)argv);
        else
            scan.first_operand = optind;
        while (optind < argc && is_operand(argv[optind])) ++optind;
        scan.after_operands = optind;
    }
    if (optind >= argc) goto end;
    arg = argv[optind];
    if (!__getopt_scan) {
        if (is_operand(arg)) {
            if (!return_operands) goto end;
            optarg = argv[optind++];
            return 1;
        }
        if (arg[1] == '-') {
            if (arg[2]) return long_option(argc, argv, arg + 2, options,
                index, quiet, 0);
            ++optind;
            if (permute && scan.first_operand != scan.after_operands)
                move_options((char **)argv);
            goto end;
        }
        short_option = strchr(shorts + quiet, arg[1]);
        if (long_only && (arg[2] || !short_option)) {
            previous = optind;
            status = long_option(argc, argv, arg + 1, options, index, quiet,
                short_option != NULL);
            if (optind != previous) return status;
        }
    }
    position = __getopt_scan ? __getopt_scan : 1;
    short_option = strchr(shorts + quiet, arg[position]);
    if (short_option && *short_option && short_option[1] == ':' &&
        short_option[2] == ':') {
        optopt = (unsigned char)arg[position];
        if (arg[position + 1]) optarg = argv[optind] + position + 1;
        ++optind;
        __getopt_scan = 0;
        return optopt;
    }
    return getopt(argc, argv, shorts);

end:
    if (permute && scan.first_operand != scan.after_operands)
        optind = scan.first_operand;
    scan.ended = 1;
    return -1;
}

static int parse_options(int argc, char *const argv[], const char *shorts,
    const struct option *options, int *index, int long_only)
{
    int status;

    if (optreset || optind <= 0) {
        optreset = 0;
        __getopt_scan = 0;
        scan.argv = NULL;
        if (optind <= 0) optind = 1;
    }
    if (scan.argv != argv || scan.argc != argc || scan.next != optind) {
        scan.argv = argv;
        scan.argc = argc;
        scan.first_operand = optind;
        scan.after_operands = optind;
        scan.ended = 0;
    }
    status = next_option(argc, argv, shorts, options, index, long_only);
    scan.next = optind;
    return status;
}

int getopt_long(int argc, char *const argv[], const char *shorts,
    const struct option *options, int *index)
{
    return parse_options(argc, argv, shorts, options, index, 0);
}

int getopt_long_only(int argc, char *const argv[], const char *shorts,
    const struct option *options, int *index)
{
    return parse_options(argc, argv, shorts, options, index, 1);
}

char *suboptarg;

int getsubopt(char **options, char *const *names, char **value)
{
    static const char separators[] = ", \t";
    char *token, *next, *equals;
    int index;

    suboptarg = *value = NULL;
    if (!options || !*options) return -1;
    token = *options + strspn(*options, separators);
    next = token + strcspn(token, separators);
    if (*next) {
        *next++ = 0;
        next += strspn(next, separators);
    }
    *options = next;
    if (!*token) return -1;

    suboptarg = token;
    equals = strchr(token + 1, '=');
    if (equals) {
        *equals = 0;
        *value = equals + 1;
    }
    for (index = 0; names[index]; ++index)
        if (!strcmp(token, names[index])) return index;
    return -1;
}
