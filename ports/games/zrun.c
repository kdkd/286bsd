#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define EVAL_WORDS 32
#define GLOBAL_BYTES 480

static int story;
static int read_error;
static int abbreviations;
static int globals;
static int stack_depth;

static int read_byte(void)
{
    char byte[1];

    if (read(story, byte, 1) == 1) return byte[0] & 255;
    read_error = 1;
    return 0;
}

static int read_word(void)
{
    int high = read_byte();
    return (high << 8) | read_byte();
}

static int enter_at(int low, int high, int *resume)
{
    int target[2];

    resume[0] = 0;
    resume[1] = 0;
    target[0] = low;
    target[1] = high;
    return lseek32(story, resume, SEEK_CUR) || lseek32(story, target, SEEK_SET);
}

static int read_operand(int type, int *stack)
{
    int number, value, resume[2];

    if (!type) return read_word();
    number = read_byte();
    if (type == 1) return number;
    if (read_error) return 0;
    if (type != 2) {
        read_error = 1;
        return 0;
    }
    if (number >= 16 && globals) {
        if (!enter_at(globals + 2 * (number - 16), 0, resume)) {
            value = read_word();
            if (lseek32(story, resume, SEEK_SET)) read_error = 1;
            return value;
        }
    } else if (!number && stack_depth) return stack[--stack_depth];
    read_error = 1;
    return 0;
}

static int jump_relative(int offset)
{
    int target[2];

    target[0] = offset - 2;
    target[1] = offset < 2 ? -1 : 0;
    return lseek32(story, target, SEEK_CUR);
}

static int branch(int condition)
{
    int flags = read_byte();
    int offset = flags & 63;

    if (!(flags & 64)) {
        offset = (offset << 8) | read_byte();
        if (offset & 0x2000) offset = offset | 0xc000;
    }
    if (read_error) return 1;
    if ((flags >> 7) != condition) return 0;
    /* The entry cannot return to a caller. */
    if (offset == 0 || offset == 1) return 1;
    return jump_relative(offset);
}

static void zscii(int value)
{
    if (value == 13) putchar('\n');
    else if (value) putchar(value >= 32 && value <= 126 ? value : '?');
}

static int print_text(int allow_abbrev)
{
    char *punctuation = " \n0123456789.,!?_#'\"/\\-:()";
    int word, bit, symbol, shift = 0, abbreviation = -1, value = 0;
    int resume[2];
    int target[2];

    for (;;) {
        word = read_word();
        if (read_error) return 1;
        for (bit = 10; bit >= 0; bit = bit - 5) {
            symbol = (word >> bit) & 31;
            if (shift >= 3) {
                value = (value << 5) | symbol;
                if (shift == 4) {
                    zscii(value);
                    shift = 0;
                } else shift = 4;
                continue;
            }
            if (abbreviation >= 0) {
                target[0] = abbreviations + 2 * (abbreviation + symbol);
                target[1] = (target[0] ^ 0x8000) < (abbreviations ^ 0x8000);
                if (enter_at(target[0], target[1], resume)) return 1;
                value = read_word();
                target[0] = value << 1;
                target[1] = (value >> 15) & 1;
                if (read_error || lseek32(story, target, SEEK_SET) || print_text(0)) return 1;
                if (lseek32(story, resume, SEEK_SET)) return 1;
                abbreviation = -1;
                shift = 0;
                continue;
            }
            if (!symbol) putchar(' ');
            else if (symbol < 4) {
                if (!allow_abbrev || !abbreviations) return 1;
                abbreviation = (symbol - 1) * 32;
                continue;
            } else if (symbol < 6) {
                shift = symbol - 3;
                continue;
            } else if (shift == 2) {
                if (symbol == 6) {
                    value = 0;
                    shift = 3;
                    continue;
                } else putchar(punctuation[symbol - 6]);
            } else if (shift) putchar('A' + symbol - 6);
            else putchar('a' + symbol - 6);
            shift = 0;
        }
        if (word < 0) return shift >= 3 || abbreviation >= 0;
    }
}

static int print_at(int low, int high)
{
    int resume[2];

    if (enter_at(low, high, resume)) return 1;
    if (print_text(1)) return 1;
    return lseek32(story, resume, SEEK_SET);
}

int main(int argc, char **argv)
{
    unsigned char header[64];
    int target[2], stack[EVAL_WORDS];
    int opcode, kind, operand, high;

    if (argc != 2) {
        puts("usage: zrun STORY");
        return 1;
    }
    story = open(argv[1], O_RDONLY);
    if (story < 0 || read(story, header, 64) != 64 || header[0] != 3) {
        puts("zrun: expected a version 3 story");
        return 1;
    }
    target[0] = (header[6] << 8) | header[7];
    target[1] = 0;
    abbreviations = (header[24] << 8) | header[25];
    operand = (header[12] << 8) | header[13];
    high = (header[14] << 8) | header[15];
    if ((operand ^ 0x8000) >= (64 ^ 0x8000) &&
        (high ^ 0x8000) >= ((64 + GLOBAL_BYTES) ^ 0x8000) &&
        (operand ^ 0x8000) <= ((high - GLOBAL_BYTES) ^ 0x8000)) globals = operand;
    if (lseek32(story, target, SEEK_SET)) return 1;
    for (;;) {
        opcode = read_byte();
        if (read_error) break;
        if (opcode == 0xba) return 0;
        if (opcode == 0xb2) {
            if (print_text(1)) break;
            continue;
        }
        if (opcode == 0xbb) {
            putchar('\n');
            continue;
        }
        if (opcode == 0xb4) continue;
        if (opcode == 0xe5 || opcode == 0xe6 || opcode == 0xe8) {
            kind = read_byte();
            if ((kind & 63) != 63 || kind == 255) break;
            operand = read_operand(kind >> 6, stack);
            if (read_error) break;
            if (opcode == 0xe5) zscii(operand);
            else if (opcode == 0xe6) printf("%d", operand);
            else {
                if (stack_depth == EVAL_WORDS) break;
                stack[stack_depth++] = operand;
            }
            continue;
        }
        kind = opcode & 0xcf;
        if (opcode < 0xb0 && (kind == 0x80 || kind == 0x8c || kind == 0x8d || kind == 0x87)) {
            operand = read_operand((opcode >> 4) & 3, stack);
            if (read_error) break;
            if (kind == 0x80) {
                if (branch(!operand)) break;
            } else if (kind == 0x8c) {
                if (jump_relative(operand)) break;
            } else {
                high = 0;
                if (kind == 0x8d) {
                    high = (operand >> 15) & 1;
                    operand = operand << 1;
                }
                if (print_at(operand, high)) break;
            }
            continue;
        }
        printf("zrun: unsupported opcode %u\n", opcode);
        return 1;
    }
    puts("zrun: incomplete or invalid story data");
    return 1;
}
