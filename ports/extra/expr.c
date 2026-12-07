#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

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

static char *decimal(char *end, int value)
{
    int negative = value < 0;

    *end = 0;
    if (!negative) value = -value;
    do {
        end--;
        *end = '0' - value % 10;
        value /= 10;
    } while (value);
    if (negative) {
        end--;
        *end = '-';
    }
    return end;
}

static int operator_of(char *word)
{
    int first = word[0];

    if (!first) return 0;
    if (!word[1] && strchr("()|&=<>+-*/%", first)) return first;
    if (word[1] == '=' && !word[2] && strchr("<>=!", first)) return first + 128;
    return 0;
}

static int precedence(int op)
{
    if (op == ')' || op == 2) return 0;
    if (op == '|') return 1;
    if (op == '&') return 2;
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

int main(int argc, char **argv)
{
    int ops[8];
    char *words[8];
    int values[8];
    char buffer[14];
    char *left, *right;
    int depth = 0, top = 0, need = 1, at, incoming, priority, op;
    int lhs, rhs, a, b, order;

    for (at = 1; at <= argc; at++) {
        incoming = 2;
        if (at < argc) incoming = operator_of(argv[at]);
        if (need) {
            if (incoming == '(') {
                ops[depth++] = incoming;
                continue;
            }
            if (incoming) return syntax();
            left = argv[at];
            a = *left;
            if (parse_integer(left)) {
                left = 0;
                a = integer;
            }
            words[top] = left;
            values[top++] = a;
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
            rhs = --top;
            lhs = rhs - 1;
            left = words[lhs];
            right = words[rhs];
            a = values[lhs];
            b = values[rhs];
            if (op == '|') {
                if (a) continue;
                left = right;
                a = b;
            } else if (op == '&') {
                if (a && b) continue;
                left = 0;
                a = 0;
            } else if (order == 3) {
                if (!left && !right) order = (a > b) - (a < b);
                else {
                    if (!left) left = decimal(&buffer[6], a);
                    if (!right) right = decimal(&buffer[13], b);
                    order = strcmp(left, right);
                }
                left = 0;
                a = relation(op, order);
            } else {
                if (left || right) return invalid("expr: integer operands required");
                a = arithmetic(op, a, b);
                if (overflow) return invalid("expr: arithmetic out of range or division by zero");
            }
            words[lhs] = left;
            values[lhs] = a;
        }
        if (incoming == 2) break;
        if (incoming == ')') {
            if (!depth) return syntax();
            depth--;
        } else {
            ops[depth++] = incoming;
            need = 1;
        }
    }
    if (depth) return syntax();
    left = words[0];
    if (!left) left = decimal(&buffer[6], values[0]);
    puts(left);
    return !values[0];
}
