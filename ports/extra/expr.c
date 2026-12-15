#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define NUMBER_BYTES 7
#define NUMBER_CAPACITY (16 * NUMBER_BYTES)

static int integer;
static int overflow;

static int invalid(char *message)
{
    write(2, message, strlen(message));
    write(2, "\r\n", 2);
    return 2;
}

static int syntax(void)
{
    return invalid("expr: invalid expression");
}

static int parse_integer(char *text)
{
    int negative = text[0] == '-', i = negative, value = 0, digit;

    if (!text[i]) return 0;
    while (text[i]) {
        digit = text[i++];
        if (!isdigit(digit) || value < -3276) return 0;
        digit -= '0';
        if (value == -3276 && digit > 7 + negative) return 0;
        value = value * 10 - digit;
    }
    integer = negative ? value : -value;
    return 1;
}

/* Compare the significant decimal digits without converting to a machine word. */
static char *decimal_digits(char *text)
{
    char *digits;

    if (*text == '-') text++;
    if (!isdigit((unsigned char)*text)) return 0;
    while (*text == '0') text++;
    digits = text;
    while (isdigit((unsigned char)*text)) text++;
    return *text ? 0 : digits;
}

static int compare(char *left, char *right)
{
    char *a = decimal_digits(left), *b = decimal_digits(right);
    int negative, other_negative, order;

    if (!a || !b) return strcmp(left, right);
    negative = *a && *left == '-';
    other_negative = *b && *right == '-';
    if (negative != other_negative) return other_negative - negative;
    order = (int)strlen(a) - (int)strlen(b);
    if (!order) order = strcmp(a, b);
    return negative ? -order : order;
}

/* The matcher sends a capture offset and length. Offset -1 means length only. */
static int regex(char *text, char *pattern, int *result)
{
    char *args[4];
    int fds[2], status[1];
    int child, got = 0, length;

    if (pipe(fds)) return 1;
    child = fork();
    if (!child) {
        close(fds[0]);
        if (fds[1] != STDOUT_FILENO) {
            if (dup2(fds[1], STDOUT_FILENO) < 0) exit(2);
            close(fds[1]);
        }
        args[0] = "expr-match";
        args[1] = text;
        args[2] = pattern;
        args[3] = 0;
        execvp(args[0], args);
        execv("/usr/bin/expr-match", args);
        execv("/spool/bin/expr-match", args);
        exit(2);
    }
    close(fds[1]);
    if (child > 0) got = read(fds[0], (char *)result, 2 * sizeof(int));
    close(fds[0]);
    if (child < 0 || waitpid(child, status, 0) != child || status[0] ||
        got != 2 * sizeof(int)) return 1;
    length = strlen(text);
    if (result[0] < -1 || result[0] > length || result[1] < 0) return 1;
    if (result[0] >= 0) length -= result[0];
    return result[1] > length;
}

static int operator_of(char *word)
{
    int first = word[0];

    if (!first) return 0;
    if (!word[1] && strchr("()|&=<>+-*/%:", first)) return first;
    if (word[1] == '=' && !word[2] && strchr("<>=!", first)) return first + 128;
    return 0;
}

static int precedence(int op)
{
    if (op == ')' || op == 2) return 0;
    if (op == '|') return 1;
    if (op == '&') return 2;
    if (op == ':') return 6;
    if (op == '+' || op == '-') return 4;
    if (op == '*' || op == '/' || op == '%') return 5;
    return 3;
}

static int relation(int op, int order)
{
    if (op == '<') return order < 0;
    if (op == '>') return order > 0;
    if (op == '<' + 128) return order <= 0;
    if (op == '>' + 128) return order >= 0;
    if (op == '!' + 128) return order != 0;
    return order == 0;
}

static int arithmetic(int op, int a, int b)
{
    int value[1];

    if (op == '+') overflow = __builtin_add_overflow(a, b, value);
    else if (op == '-') overflow = __builtin_sub_overflow(a, b, value);
    else if (op == '*') overflow = __builtin_mul_overflow(a, b, value);
    else {
        if (!b || (a == -32768 && b == -1)) {
            overflow = !b || op == '/';
            return 0;
        }
        if (op == '/') return a / b;
        return a % b;
    }
    return value[0];
}

static int truth(char *word)
{
    if (!*word) return 0;
    return !parse_integer(word) || integer != 0;
}

int main(int argc, char **argv)
{
    int ops[8];
    char *words[8];
    char numbers[NUMBER_CAPACITY];
    int result[2];
    char *left, *right;
    int depth = 0, top = 0, need = 1, at, incoming, priority, op;
    int lhs, a, b, order, used = 0;

    for (at = 1; at <= argc; at++) {
        incoming = 2;
        if (at < argc) incoming = operator_of(argv[at]);
        if (need) {
            if (incoming == '(' && depth < 8) {
                ops[depth++] = incoming;
                continue;
            }
            if (incoming || top == 8) return syntax();
            words[top++] = argv[at];
            need = 0;
            continue;
        }
        if (!incoming || incoming == '(') return syntax();
        priority = precedence(incoming);
        while (depth) {
            op = ops[depth - 1];
            order = precedence(op);
            if (op == '(' || order < priority) break;
            depth--;
            if (top < 2) return syntax();
            right = words[--top];
            lhs = top - 1;
            left = words[lhs];
            if (op == '|') {
                if (!truth(left)) words[lhs] = right;
                continue;
            }
            if (op == '&') {
                if (!truth(left) || !truth(right)) words[lhs] = "0";
                continue;
            }
            if (op == ':') {
                if (regex(left, right, result)) return invalid("expr: invalid or complex regular expression");
                if (result[0] >= 0) {
                    left[result[0] + result[1]] = 0;
                    words[lhs] = left + result[0];
                    continue;
                }
                a = result[1];
            } else if (order == 3) {
                a = relation(op, compare(left, right));
            } else {
                a = parse_integer(left);
                b = integer;
                if (!parse_integer(right) || !a) return invalid("expr: integer operands required");
                a = arithmetic(op, b, integer);
                if (overflow) return invalid("expr: arithmetic out of range or division by zero");
            }
            if (used == NUMBER_CAPACITY) return syntax();
            snprintf(numbers + used, NUMBER_BYTES, "%d", a);
            words[lhs] = numbers + used;
            used += NUMBER_BYTES;
        }
        if (incoming == 2) break;
        if (incoming == ')') {
            if (!depth) return syntax();
            depth--;
        } else {
            if (depth == 8) return syntax();
            ops[depth++] = incoming;
            need = 1;
        }
    }
    if (depth) return syntax();
    left = words[0];
    puts(left);
    return !truth(left);
}
