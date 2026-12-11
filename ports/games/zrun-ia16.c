#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define EVAL_WORDS 128
#define GLOBAL_WORDS 240
#define CALL_WORDS 512
#define FRAME_WORDS 7
#define STORY_PAGE_BYTES 128

static int story;
static unsigned long cursor, story_size, cached_at;
static unsigned int cached_size;
static unsigned char cached[STORY_PAGE_BYTES];
static int read_error;
static int abbreviations;
static int globals_present;
static unsigned int globals_at, objects_at, dictionary_at;
static int expect_linefeed;
static unsigned char *dynamic;
static unsigned int dynamic_size;
static int stack_depth;
static int stack_base;
static int frame = -1;
static int frame_end;
static int stopped;
static int frames[CALL_WORDS];

static const char alphabet2[] = " \n0123456789.,!?_#'\"/\\-:()";

static unsigned long story_position(const int *position)
{
    return ((unsigned long)(unsigned int)position[1] << 16) | (unsigned int)position[0];
}

static void position_words(unsigned long position, int *words)
{
    words[0] = (int)position;
    words[1] = (int)(position >> 16);
}

static int refill_story(void)
{
    int position[2], size;

    cached_size = 0;
    cached_at = cursor & ~(STORY_PAGE_BYTES - 1UL);
    position_words(cached_at, position);
    if (lseek32(story, position, SEEK_SET)) return 1;
    size = read(story, cached, sizeof(cached));
    if (size < 1) return 1;
    cached_size = size;
    return cursor - cached_at >= cached_size;
}

static int read_byte(void)
{
    if (cursor < dynamic_size) return dynamic[(unsigned int)cursor++];
    if (cursor < story_size && ((cursor >= cached_at && cursor - cached_at < cached_size) || !refill_story()))
        return cached[(unsigned int)(cursor++ - cached_at)];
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
    int words[2];
    long offset;

    words[0] = low;
    words[1] = high;
    offset = (long)story_position(words);
    if (origin == SEEK_CUR) offset += (long)cursor;
    if (offset < 0 || (unsigned long)offset > story_size) return 1;
    cursor = offset;
    return 0;
}

static int enter_at(int low, int high, int *resume)
{
    position_words(cursor, resume);
    return seek_story(low, high, SEEK_SET);
}

static int load_dynamic(unsigned int size)
{
    unsigned int filled = 0, count;
    int amount, position[2] = { 0, 0 };

    if (size < 64) return 0;
    dynamic = malloc(size);
    if (!dynamic || size > story_size || lseek32(story, position, SEEK_SET)) return 1;
    while (filled < size) {
        count = size - filled;
        if (count > 512) count = 512;
        amount = read(story, dynamic + filled, count);
        if (amount <= 0) return 1;
        filled += amount;
    }
    dynamic_size = size;
    return 0;
}

static int story_memory(unsigned int address, int word)
{
    int resume[2], value;

    if (address < dynamic_size && (!word || address + 1 < dynamic_size))
        return word ? (dynamic[address] << 8) | dynamic[address + 1] : dynamic[address];
    if ((word && address == 65535U) || enter_at(address, 0, resume)) {
        read_error = 1;
        return 0;
    }
    value = word ? read_word() : read_byte();
    if (seek_story(resume[0], resume[1], SEEK_SET)) read_error = 1;
    return value;
}

static int story_store(unsigned int address, int value, int word)
{
    if (address >= dynamic_size || (word && address + 1 >= dynamic_size)) return 1;
    if (word) dynamic[address++] = (unsigned int)value >> 8;
    dynamic[address] = value;
    return 0;
}

static unsigned int object_address(int object)
{
    unsigned int address;

    if (object > 0 && object <= 255 && objects_at >= 64 && objects_at < dynamic_size) {
        address = 62 + (object - 1) * 9;
        if (address + 9 <= dynamic_size - objects_at) return objects_at + address;
    }
    read_error = 1;
    return 0;
}

static int remove_object(int object)
{
    unsigned int address = object_address(object), link;
    int parent, hops = 0;

    if (read_error) return 1;
    parent = dynamic[address + 4];
    if (parent) {
        link = object_address(parent) + 6;
        while (!read_error && dynamic[link] != object) {
            if (++hops == 255 || !dynamic[link]) return 1;
            link = object_address(dynamic[link]) + 5;
        }
        if (read_error) return 1;
        dynamic[link] = dynamic[address + 5];
    }
    dynamic[address + 4] = 0;
    dynamic[address + 5] = 0;
    return 0;
}

static int insert_object(int object, int destination)
{
    unsigned int address = object_address(object), dest = object_address(destination), parent = dest;
    int root = destination, hops = 0;

    while (!read_error && root) {
        if (root == object || ++hops == 255) return 1;
        root = dynamic[parent + 4];
        if (root) parent = object_address(root);
    }
    if (read_error || remove_object(object)) return 1;
    dynamic[address + 4] = destination;
    dynamic[address + 5] = dynamic[dest + 6];
    dynamic[dest + 6] = object;
    return 0;
}

static int object_attribute(int object, int attribute, int operation)
{
    unsigned int address = object_address(object);
    unsigned int mask;

    if (!address || attribute < 0 || attribute >= 32) {
        read_error = 1;
        return 0;
    }
    address += attribute >> 3;
    mask = 0x80U >> (attribute & 7);
    if (operation == 10) return (dynamic[address] & mask) != 0;
    if (operation == 11) dynamic[address] |= mask;
    else dynamic[address] &= ~mask;
    return 0;
}

static unsigned int property_table(int object)
{
    unsigned int address = object_address(object);

    if (address) {
        address = story_memory(address + 7, 1);
        if (address >= 64 && address < dynamic_size &&
            (unsigned int)(1 + 2 * dynamic[address]) < dynamic_size - address)
            return address;
    }
    read_error = 1;
    return 0;
}

static unsigned int find_property(int object, int number, int *size)
{
    unsigned int address = property_table(object);
    int header;

    if (!address || number < 0 || number > 31) {
        read_error = 1;
        return 0;
    }
    address += 1 + 2 * dynamic[address];
    while (address < dynamic_size) {
        header = dynamic[address++];
        if (!header || (header & 31) < number) return 0;
        *size = 1 + (header >> 5);
        if ((unsigned int)*size >= dynamic_size - address) break;
        if (!number || (header & 31) == number) return address;
        address += *size;
    }
    read_error = 1;
    return 0;
}

static int property_value(int object, int number, int operation)
{
    int size;
    unsigned int address = find_property(object, number, &size);

    if (read_error) return 0;
    if (operation == 18) return address;
    if (operation == 19) {
        if (!number) return address ? dynamic[address - 1] & 31 : 0;
        if (address) return dynamic[address + size] & 31;
        read_error = 1;
        return 0;
    }
    if (address) return story_memory(address, size > 1);
    if (!number) {
        read_error = 1;
        return 0;
    }
    return story_memory(objects_at + 2 * (number - 1), 1);
}

static int property_store(int object, int number, int value)
{
    int size;
    unsigned int address = find_property(object, number, &size);

    if (!address || !number || size > 2) return 1;
    return story_store(address, value, size == 2);
}

static int *variable_cell(int number, int *memory)
{
    if (!number && stack_depth > stack_base)
        return memory + stack_depth - 1;
    if (frame >= 0 && number > 0 && number <= frames[frame + 6])
        return frames + frame + FRAME_WORDS + number - 1;
    read_error = 1;
    return 0;
}

static int variable_value(int number, int *memory)
{
    int *cell;

    if (number >= 16 && number < 256 && globals_present)
        return story_memory(globals_at + 2 * (number - 16), 1);
    cell = variable_cell(number, memory);
    return cell ? *cell : 0;
}

static int read_operand(int type, int *memory)
{
    int number, value;

    if (!type) return read_word();
    number = read_byte();
    if (type == 1 || read_error) return number;
    value = variable_value(number, memory);
    if (!number && !read_error) --stack_depth;
    return value;
}

static int push_word(int *memory, int value)
{
    if (stack_depth == EVAL_WORDS) return 1;
    memory[stack_depth++] = value;
    return 0;
}

static int write_variable(int number, int value, int *memory)
{
    int *cell;

    if (number >= 16 && number < 256 && globals_present)
        return story_store(globals_at + 2 * (number - 16), value, 1);
    cell = variable_cell(number, memory);
    if (!cell) return 1;
    *cell = value;
    return 0;
}

static int save_value(int number, int value, int *memory)
{
    if (!number) return push_word(memory, value);
    return write_variable(number, value, memory);
}

static int update_variable(int number, int delta, int *memory)
{
    int value = (unsigned int)variable_value(number, memory) + delta;
    if (!read_error && write_variable(number, value, memory)) read_error = 1;
    return value;
}

static int return_value(int value, int *memory)
{
    int target;

    if (frame < 0) {
        stopped = 1;
        return 0;
    }
    frame_end = frame;
    stack_base = frames[frame + 1];
    stack_depth = frames[frame + 2];
    target = frames[frame + 5];
    if (seek_story(frames[frame + 3], frames[frame + 4], SEEK_SET)) return 1;
    frame = frames[frame];
    return save_value(target, value, memory);
}

static int call_routine(int *memory)
{
    int arguments[3], resume[2];
    int types = read_byte();
    int address, target, count = 0, locals, i, value;

    if (types >= 192) return 1;
    address = read_operand(types >> 6, memory);
    for (i = 4; i >= 0; i -= 2) {
        value = (types >> i) & 3;
        if (value == 3) break;
        arguments[count++] = read_operand(value, memory);
    }
    target = read_byte();
    if (read_error) return 1;
    if (!address) return save_value(target, 0, memory);
    if (enter_at(address << 1, (address >> 15) & 1, resume)) return 1;
    locals = read_byte();
    if (read_error || locals > 15 || frame_end + FRAME_WORDS + locals > CALL_WORDS) return 1;
    frames[frame_end] = frame;
    frame = frame_end;
    frames[frame + 1] = stack_base;
    frames[frame + 2] = stack_depth;
    frames[frame + 3] = resume[0];
    frames[frame + 4] = resume[1];
    frames[frame + 5] = target;
    frames[frame + 6] = locals;
    for (i = 0; i < locals; i++) {
        value = read_word();
        if (i < count) value = arguments[i];
        frames[frame + FRAME_WORDS + i] = value;
    }
    frame_end = frame + FRAME_WORDS + locals;
    stack_base = stack_depth;
    return read_error;
}

static int jump_relative(int offset)
{
    return seek_story(offset - 2, offset < 2 ? -1 : 0, SEEK_CUR);
}

static int branch(int condition, int *memory)
{
    int flags = read_byte();
    int offset = flags & 63;

    if (!(flags & 64)) {
        offset = (offset << 8) | read_byte();
        if (offset & 0x2000) offset |= 0xc000;
    }
    if (read_error) return 1;
    if ((flags >> 7) != condition) return 0;
    if (offset == 0 || offset == 1) return return_value(offset, memory);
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
    int word, bit, symbol, shift = 0, abbreviation = -1, value;
    int resume[2];

    for (;;) {
        word = read_word();
        if (read_error) return 1;
        for (bit = 10; bit >= 0; bit -= 5) {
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
                if (seek_story(resume[0], resume[1], SEEK_SET)) return 1;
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
                } else putchar(alphabet2[symbol - 6]);
            } else putchar((shift ? 'A' : 'a') + symbol - 6);
            shift = 0;
        }
        if (word < 0) return shift >= 3 || abbreviation >= 0;
    }
}

static void dictionary_symbol(unsigned int *value, int *count, int symbol)
{
    if (*count >= 6) return;
    value[*count / 3] = (value[*count / 3] << 5) | symbol;
    ++*count;
}

static unsigned int dictionary_match(unsigned int first, int stride, unsigned int entries,
    const unsigned char *word, unsigned int length)
{
    unsigned int encoded[2] = { 0, 0 }, left = 0, right = entries, mid, address, part;
    int count = 0, ch;
    const char *symbol;

    while (length-- && count < 6) {
        ch = *word++;
        if (ch >= 'a' && ch <= 'z') dictionary_symbol(encoded, &count, ch - 'a' + 6);
        else {
            dictionary_symbol(encoded, &count, 5);
            symbol = strchr(alphabet2, ch);
            if (symbol && symbol != alphabet2) dictionary_symbol(encoded, &count, symbol - alphabet2 + 6);
            else {
                dictionary_symbol(encoded, &count, 6);
                dictionary_symbol(encoded, &count, ch >> 5);
                dictionary_symbol(encoded, &count, ch & 31);
            }
        }
    }
    while (count < 6) dictionary_symbol(encoded, &count, 5);
    encoded[1] |= 0x8000U;
    while (left < right) {
        mid = left + (right - left) / 2;
        address = first + mid * stride;
        part = story_memory(address, 1);
        if (part == encoded[0]) {
            part = story_memory(address + 2, 1);
            if (part == encoded[1]) return address;
            if (part < encoded[1]) left = mid + 1;
            else right = mid;
        } else if (part < encoded[0]) left = mid + 1;
        else right = mid;
        if (read_error) return 0;
    }
    return 0;
}

static int parse_input(unsigned int text, unsigned int used, unsigned int parse)
{
    char separators[256];
    unsigned int cursor = 1, first, count, index, i, start, address;
    int separator_count, stride, words = 0, limit, ch;

    if (!dictionary_at || parse >= dynamic_size || dynamic_size - parse < 2) return 1;
    limit = dynamic[parse];
    if (2 + 4 * (unsigned int)limit > dynamic_size - parse) return 1;
    separator_count = story_memory(dictionary_at, 0);
    if (dictionary_at > 65535U - (4U + separator_count)) return 1;
    index = dictionary_at + 1;
    for (i = 0; i < (unsigned int)separator_count; i++) separators[i] = story_memory(index++, 0);
    separators[separator_count] = 0;
    stride = story_memory(index++, 0);
    count = story_memory(index, 1);
    first = index + 2;
    if (read_error || stride < 4 || (count && (first > 65532U || count - 1 > (65532U - first) / (unsigned int)stride)))
        return 1;
    while (cursor <= used && words < limit) {
        ch = dynamic[text + cursor];
        if (ch == ' ') {
            ++cursor;
            continue;
        }
        start = cursor++;
        if (!strchr(separators, ch)) {
            while (cursor <= used && dynamic[text + cursor] != ' ' &&
                !strchr(separators, dynamic[text + cursor])) ++cursor;
        }
        address = dictionary_match(first, stride, count, dynamic + text + start, cursor - start);
        if (read_error) return 1;
        index = parse + 2 + 4 * words++;
        if (story_store(index, address, 1)) return 1;
        dynamic[index + 2] = cursor - start;
        dynamic[index + 3] = start;
    }
    dynamic[parse + 1] = words;
    return 0;
}

static int read_input(unsigned int text, unsigned int parse)
{
    unsigned int used = 0, capacity;
    int ch, terminal = isatty(0);

    if (text >= dynamic_size) return 1;
    capacity = dynamic[text];
    if (capacity < 2 || capacity >= dynamic_size - text) return 1;
    for (;;) {
        ch = getchar();
        if (expect_linefeed) {
            expect_linefeed = 0;
            if (ch == '\n') continue;
        }
        if (ch == '\r' || ch == '\n' || ch == EOF) break;
        if (ch == 8 || ch == 127) {
            if (used) {
                --used;
                if (terminal) fputs("\b \b", stdout);
            }
            continue;
        }
        if (ch < 32 || ch > 126 || used >= capacity - 1) continue;
        if (terminal) putchar(ch);
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        dynamic[text + ++used] = ch;
    }
    if (ch == EOF && !used) {
        stopped = 1;
        return 0;
    }
    expect_linefeed = ch == '\r';
    putchar('\n');
    dynamic[text + used + 1] = 0;
    return parse_input(text, used, parse);
}

int main(int argc, char **argv)
{
    unsigned char header[64];
    int resume[2];
    int memory[EVAL_WORDS], opcode, kind, operand, high, types;

    if (argc != 2) {
        puts("usage: zrun STORY");
        return 1;
    }
    story = open(argv[1], O_RDONLY);
    if (story < 0 || read(story, header, 64) != 64 || header[0] != 3) {
        puts("zrun: expected a version 3 story");
        return 1;
    }
    resume[0] = 0;
    resume[1] = 0;
    if (lseek32(story, resume, SEEK_END)) return 1;
    story_size = story_position(resume);
    if (story_size < 64 || story_size > 131072UL) return 1;
    abbreviations = (header[24] << 8) | header[25];
    dictionary_at = (header[8] << 8) | header[9];
    objects_at = (header[10] << 8) | header[11];
    globals_at = (header[12] << 8) | header[13];
    if (load_dynamic((header[14] << 8) | header[15])) {
        puts("zrun: cannot load dynamic memory");
        return 1;
    }
    if (dynamic_size) dynamic[1] = (dynamic[1] | 0x10) & ~0x60;
    if (globals_at >= 64 && globals_at <= dynamic_size &&
        dynamic_size - globals_at >= 2 * GLOBAL_WORDS) globals_present = 1;
    if (seek_story((header[6] << 8) | header[7], 0, SEEK_SET)) return 1;
    while (!stopped) {
        opcode = read_byte();
        if (read_error) break;
        if (opcode == 0xba) return 0;
        if (opcode == 0xbc) continue;
        if (opcode == 0xe4) {
            types = read_byte();
            if ((types >> 6) == 3 || ((types >> 4) & 3) == 3 || (types & 15) != 15) break;
            high = read_operand(types >> 6, memory);
            operand = read_operand((types >> 4) & 3, memory);
            if (read_error || read_input(high, operand)) break;
            continue;
        }
        if (opcode == 0xe0) {
            if (call_routine(memory)) break;
            continue;
        }
        if (opcode >= 0xe1 && opcode <= 0xe3) {
            types = read_byte();
            if ((types >> 6) == 3 || ((types >> 4) & 3) == 3 ||
                ((types >> 2) & 3) == 3 || (types & 3) != 3) break;
            high = read_operand(types >> 6, memory);
            operand = read_operand((types >> 4) & 3, memory);
            kind = read_operand((types >> 2) & 3, memory);
            if (read_error) break;
            if (opcode == 0xe3) {
                if (property_store(high, operand, kind)) break;
            } else if (story_store(high + (unsigned int)operand *
                (opcode == 0xe1 ? 2 : 1), kind, opcode == 0xe1)) break;
            continue;
        }
        if (opcode == 0xb0 || opcode == 0xb1 || opcode == 0xb8) {
            operand = opcode == 0xb0;
            if (opcode == 0xb8) {
                if (stack_depth <= stack_base) break;
                operand = memory[--stack_depth];
            }
            if (return_value(operand, memory)) break;
            continue;
        }
        if (opcode == 0xb9) {
            if (stack_depth <= stack_base) break;
            --stack_depth;
            continue;
        }
        if (opcode == 0xb3) {
            if (print_text(1)) break;
            putchar('\n');
            if (return_value(1, memory)) break;
            continue;
        }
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
        if (kind && kind <= 24) {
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
                if (read_error || branch(kind, memory)) break;
                continue;
            }
            if (read_error) break;
            if (kind <= 3) {
                if (branch(kind == 2 ? high < operand : high > operand, memory)) break;
                continue;
            }
            if (kind == 4 || kind == 5) {
                high = update_variable(high, kind == 4 ? -1 : 1, memory);
                if (read_error || branch(kind == 4 ? high < operand : high > operand, memory)) break;
                continue;
            }
            if (kind == 6 || kind == 7 || kind == 10) {
                int condition;
                if (kind == 6) {
                    unsigned int address = object_address(high);
                    if (read_error) break;
                    condition = dynamic[address + 4] == operand;
                } else if (kind == 7) condition = (high & operand) == operand;
                else condition = object_attribute(high, operand, kind);
                if (read_error || branch(condition, memory)) break;
                continue;
            }
            if (kind == 14) {
                if (insert_object(high, operand)) break;
                continue;
            }
            if (kind == 11 || kind == 12) {
                object_attribute(high, operand, kind);
                if (read_error) break;
                continue;
            }
            if (kind != 13) {
                if (kind == 8) operand = high | operand;
                else if (kind == 9) operand = high & operand;
                else if (kind == 15 || kind == 16) {
                    operand = story_memory(high + (unsigned int)operand *
                        (kind == 15 ? 2 : 1), kind == 15);
                } else if (kind <= 19) operand = property_value(high, operand, kind);
                else if (kind == 20) operand = (unsigned int)high + operand;
                else if (kind == 21) operand = (unsigned int)high - operand;
                else if (kind == 22) operand = (unsigned int)high * operand;
                else if (!operand) break;
                else if (high == -32768 && operand == -1) operand = kind == 23 ? -32768 : 0;
                else operand = kind == 23 ? high / operand : high % operand;
                high = read_byte();
                if (read_error) break;
                if (!high) {
                    if (push_word(memory, operand)) break;
                    continue;
                }
            }
            if (write_variable(high, operand, memory)) break;
            continue;
        }
        kind = opcode & 0xcf;
        if (opcode < 0xb0 && ((kind >= 0x80 && kind <= 0x86) || (kind >= 0x89 && kind <= 0x8b) || kind == 0x8e || kind == 0x8c || kind == 0x8d || kind == 0x87)) {
            operand = read_operand((opcode >> 4) & 3, memory);
            if (read_error) break;
            if (kind == 0x80) {
                if (branch(!operand, memory)) break;
            } else if (kind >= 0x81 && kind <= 0x83) {
                unsigned int address = object_address(operand);
                high = read_byte();
                if (read_error) break;
                operand = dynamic[address + (kind == 0x81 ? 5 : kind == 0x82 ? 6 : 4)];
                if (save_value(high, operand, memory) || (kind != 0x83 && branch(operand != 0, memory))) break;
            } else if (kind == 0x84) {
                high = read_byte();
                if ((operand && (unsigned int)operand >= dynamic_size) || read_error ||
                    save_value(high, operand ? 1 + (dynamic[operand - 1] >> 5) : 0, memory)) break;
            } else if (kind == 0x85 || kind == 0x86) {
                update_variable(operand, kind == 0x85 ? 1 : -1, memory);
                if (read_error) break;
            } else if (kind == 0x8e) {
                high = read_byte();
                operand = variable_value(operand, memory);
                if (read_error || save_value(high, operand, memory)) break;
            } else if (kind == 0x89) {
                if (remove_object(operand)) break;
            } else if (kind == 0x8a) {
                unsigned int address = property_table(operand);
                if (read_error) break;
                if (dynamic[address] && (enter_at(address + 1, 0, resume) ||
                    print_text(1) || seek_story(resume[0], resume[1], SEEK_SET))) break;
            } else if (kind == 0x8b) {
                if (return_value(operand, memory)) break;
            } else if (kind == 0x8c) {
                if (jump_relative(operand)) break;
            } else {
                high = 0;
                if (kind == 0x8d) {
                    high = (operand >> 15) & 1;
                    operand = operand << 1;
                }
                if (enter_at(operand, high, resume) || print_text(1) ||
                    seek_story(resume[0], resume[1], SEEK_SET)) break;
            }
            continue;
        }
        printf("zrun: unsupported opcode %u\n", opcode);
        return 1;
    }
    if (stopped) return 0;
    puts("zrun: incomplete or invalid story data");
    return 1;
}
