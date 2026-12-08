#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define EVAL_WORDS 32
#define GLOBAL_WORDS 240

static int story;
static int read_error;
static int abbreviations;
static int globals_present;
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

static int seek_story(int low, int high, int origin)
{
    int position[2];

    position[0] = low;
    position[1] = high;
    return lseek32(story, position, origin);
}

static int enter_at(int low, int high, int *resume)
{
    resume[0] = 0;
    resume[1] = 0;
    return lseek32(story, resume, SEEK_CUR) || seek_story(low, high, SEEK_SET);
}

static int variable_slot(int number)
{
    if (!number && stack_depth) return GLOBAL_WORDS + stack_depth - 1;
    if (number >= 16 && number < 256 && globals_present) return number - 16;
    read_error = 1;
    return -1;
}

static int read_operand(int type, int *memory)
{
    int number, offset;

    if (!type) return read_word();
    number = read_byte();
    if (type == 1 || read_error) return number;
    offset = variable_slot(number);
    if (offset < 0) return 0;
    if (!number) stack_depth--;
    return memory[offset];
}

static int push_word(int *memory, int value)
{
    if (stack_depth == EVAL_WORDS) return 1;
    memory[GLOBAL_WORDS + stack_depth++] = value;
    return 0;
}

static int jump_relative(int offset)
{
    return seek_story(offset - 2, offset < 2 ? -1 : 0, SEEK_CUR);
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
    if (offset == 0 || offset == 1) return 1;
    return jump_relative(offset);
}

static void zscii(int value)
{
    if (!value) return;
    if (value == 13) value = '\n';
    else if (value < 32 || value > 126) value = '?';
    putchar(value);
}

static int print_text(int allow_abbrev)
{
    char *punctuation = " \n0123456789.,!?_#'\"/\\-:()";
    int word, bit, symbol, shift = 0, abbreviation = -1, value = 0;
    int resume[2];

    for (;;) {
        word = read_word();
        if (read_error) return 1;
        for (bit = 10; bit >= 0; bit = bit - 5) {
            symbol = (word >> bit) & 31;
            if (shift >= 3) {
                if (shift == 4) {
                    zscii(value | symbol);
                    shift = 0;
                } else {
                    value = symbol << 5;
                    shift = 4;
                }
                continue;
            }
            if (abbreviation >= 0) {
                value = abbreviations + 2 * (abbreviation + symbol);
                if (enter_at(value, (value ^ 0x8000) < (abbreviations ^ 0x8000), resume)) return 1;
                value = read_word();
                if (read_error || seek_story(value << 1, (value >> 15) & 1, SEEK_SET) || print_text(0)) return 1;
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
                    shift = 3;
                    continue;
                } else putchar(punctuation[symbol - 6]);
            } else putchar((shift ? 'A' : 'a') + symbol - 6);
            shift = 0;
        }
        if (word < 0) return shift >= 3 || abbreviation >= 0;
    }
}

int main(int argc, char **argv)
{
    unsigned char header[64];
    int resume[2];
    int memory[GLOBAL_WORDS + EVAL_WORDS], opcode, kind, operand, high, types;

    if (argc != 2) {
        puts("usage: zrun STORY");
        return 1;
    }
    story = open(argv[1], O_RDONLY);
    if (story < 0 || read(story, header, 64) != 64 || header[0] != 3) {
        puts("zrun: expected a version 3 story");
        return 1;
    }
    abbreviations = (header[24] << 8) | header[25];
    operand = (header[12] << 8) | header[13];
    high = (header[14] << 8) | header[15];
    if ((header[12] || header[13] >= 64) &&
        (operand ^ 0x8000) <= (high ^ 0x8000) &&
        ((high - operand) ^ 0x8000) >= ((2 * GLOBAL_WORDS) ^ 0x8000) &&
        !seek_story(operand, 0, SEEK_SET)) {
        for (kind = 0; kind < GLOBAL_WORDS && !read_error; kind++) memory[kind] = read_word();
        globals_present = !read_error;
    }
    if (seek_story((header[6] << 8) | header[7], 0, SEEK_SET)) return 1;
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
            operand = read_operand(kind >> 6, memory);
            if (read_error) break;
            if (opcode == 0xe5) zscii(operand);
            else if (opcode == 0xe6) printf("%d", operand);
            else if (push_word(memory, operand)) break;
            continue;
        }
        kind = opcode & 0x9f;
        if ((opcode & 0xe0) == 0xc0) kind = opcode & 31;
        if ((kind && kind <= 3) || kind == 13 || (kind >= 20 && kind <= 22)) {
            types = opcode >= 0xc0 ? read_byte() : 0x5f + (opcode & 64) + ((opcode & 32) >> 1);
            if (types >= 192 || (types & 48) == 48) break;
            if ((types & 15) != 15 && (kind != 1 || (types & 12) == 12)) break;
            high = read_operand(types >> 6, memory);
            operand = read_operand((types >> 4) & 3, memory);
            if (kind == 1) {
                kind = high == operand;
                types &= 15;
                for (; types < 12; types = (types * 4 + 3) & 15)
                    kind |= high == read_operand(types >> 2, memory);
                if (read_error || branch(kind)) break;
                continue;
            }
            if (read_error) break;
            if (kind <= 3) {
                if (kind == 2) kind = high < operand;
                else kind = high > operand;
                if (branch(kind)) break;
                continue;
            }
            if (kind != 13) {
                if (kind == 20) operand = high + operand;
                else if (kind == 21) operand = high - operand;
                else operand = high * operand;
                high = read_byte();
                if (read_error) break;
                if (!high) {
                    if (push_word(memory, operand)) break;
                    continue;
                }
            }
            kind = variable_slot(high);
            if (kind < 0) break;
            memory[kind] = operand;
            continue;
        }
        kind = opcode & 0xcf;
        if (opcode < 0xb0 && (kind == 0x80 || kind == 0x8c || kind == 0x8d || kind == 0x87)) {
            operand = read_operand((opcode >> 4) & 3, memory);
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
                if (enter_at(operand, high, resume) || print_text(1) ||
                    lseek32(story, resume, SEEK_SET)) break;
            }
            continue;
        }
        printf("zrun: unsupported opcode %u\n", opcode);
        return 1;
    }
    puts("zrun: incomplete or invalid story data");
    return 1;
}
