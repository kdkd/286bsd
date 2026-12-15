#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define EVAL_WORDS 128
#define GLOBAL_WORDS 240
#define CALL_WORDS 512
#define STORY_PAGE_BYTES 512
#define STORY_CACHE_PAGES 2
#define SAVE_PATH_BYTES 64
#define FLAGS2_LOW 17
#define TRANSCRIPT_FLAG 1
#define MEMORY_STREAMS 16

enum {
    FRAME_PREV, FRAME_BASE, FRAME_DEPTH, FRAME_PC_LO, FRAME_PC_HI,
    FRAME_TARGET, FRAME_LOCALS, FRAME_ARGS, FRAME_WORDS
};

struct story_page {
    unsigned int number, size;
    unsigned char bytes[STORY_PAGE_BYTES];
};

struct output_table {
    unsigned int address, length;
};

static int story;
static unsigned long cursor, story_size;
static struct story_page pages[STORY_CACHE_PAGES] __attribute__((section(".bss.low")));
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
static int frames[CALL_WORDS] __attribute__((section(".bss.low")));
static unsigned char story_id[10];
static int story_id_ready;
static unsigned short random_state;
static int screen_output = 1;
static int transcript = -1;
static unsigned int transcript_size;
static int transcript_failed;
static unsigned char transcript_buffer[128] __attribute__((section(".bss.low")));
static struct output_table output_tables[MEMORY_STREAMS] __attribute__((section(".bss.low")));
static unsigned int output_depth;

static const char alphabet2[] = " \n0123456789.,!?_#'\"/\\-:()";

static int file_bytes(int fd, void *bytes, unsigned int length, int writing);

static unsigned long story_position(const int *position)
{
    return ((unsigned long)(unsigned int)position[1] << 16) | (unsigned int)position[0];
}

static void position_words(unsigned long position, int *words)
{
    words[0] = (int)position;
    words[1] = (int)(position >> 16);
}

static int refill_story(struct story_page *page, unsigned int number)
{
    int position[2];
    unsigned long offset = (unsigned long)number * STORY_PAGE_BYTES;
    unsigned int size = sizeof(page->bytes);

    page->size = 0;
    if (story_size - offset < size) size = (unsigned int)(story_size - offset);
    position_words(offset, position);
    if (lseek32(story, position, SEEK_SET) || file_bytes(story, page->bytes, size, 0)) return 1;
    page->number = number;
    page->size = size;
    return 0;
}

static int read_byte(void)
{
    struct story_page *page;
    unsigned int number, offset;

    if (cursor < dynamic_size) return dynamic[(unsigned int)cursor++];
    if (cursor < story_size) {
        number = cursor / STORY_PAGE_BYTES;
        offset = (unsigned int)cursor & (STORY_PAGE_BYTES - 1);
        page = &pages[number & (STORY_CACHE_PAGES - 1)];
        if ((page->number == number && offset < page->size) ||
            (!refill_story(page, number) && offset < page->size)) {
            ++cursor;
            return page->bytes[offset];
        }
    }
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
    int position[2] = { 0, 0 };

    if (size < 64) return 0;
    if (size > story_size) return 1;
    if (!dynamic) dynamic = malloc(size);
    if (!dynamic || lseek32(story, position, SEEK_SET) ||
        file_bytes(story, dynamic, size, 0)) return 1;
    dynamic_size = size;
    return 0;
}

static int random_number(int range)
{
    unsigned int bound, threshold;

    if (range < 0) {
        random_state = range;
        return 0;
    }
    if (!range) {
        struct timespec now;

        random_state += 0x9e37U;
        if (!clock_gettime(CLOCK_MONOTONIC, &now))
            random_state ^= (unsigned int)now.tv_sec ^ (unsigned int)(now.tv_nsec >> 8);
        if (!random_state) random_state = 1;
        return 0;
    }
    bound = range;
    /* This sequence visits every nonzero 16-bit value. Reject its remainder. */
    threshold = 65535U % bound;
    do {
        random_state ^= random_state << 7;
        random_state ^= random_state >> 9;
        random_state ^= random_state << 8;
    } while (random_state <= threshold);
    return 1 + (random_state - 1) % bound;
}

static int start_story(unsigned int size, unsigned int initial_pc)
{
    int flags = dynamic_size ? dynamic[FLAGS2_LOW] & 3 : -1;

    if (load_dynamic(size)) return 1;
    if (dynamic_size) {
        dynamic[1] = (dynamic[1] | 0x10) & ~0x60;
        if (flags >= 0) dynamic[FLAGS2_LOW] = (dynamic[FLAGS2_LOW] & ~3) | flags;
        if (transcript < 0) dynamic[FLAGS2_LOW] &= ~TRANSCRIPT_FLAG;
    }
    screen_output = 1;
    output_depth = 0;
    stack_depth = stack_base = frame_end = 0;
    frame = -1;
    random_number(0);
    return seek_story(initial_pc, 0, SEEK_SET);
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
    if (transcript < 0 &&
        (address == FLAGS2_LOW || (word && address == FLAGS2_LOW + 1)))
        dynamic[FLAGS2_LOW] &= ~TRANSCRIPT_FLAG;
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
    if (frame >= 0 && number > 0 && number <= frames[frame + FRAME_LOCALS])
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
    stack_base = frames[frame + FRAME_BASE];
    stack_depth = frames[frame + FRAME_DEPTH];
    target = frames[frame + FRAME_TARGET];
    if (seek_story(frames[frame + FRAME_PC_LO], frames[frame + FRAME_PC_HI], SEEK_SET)) return 1;
    frame = frames[frame + FRAME_PREV];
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
    frames[frame_end + FRAME_PREV] = frame;
    frame = frame_end;
    frames[frame + FRAME_BASE] = stack_base;
    frames[frame + FRAME_DEPTH] = stack_depth;
    frames[frame + FRAME_PC_LO] = resume[0];
    frames[frame + FRAME_PC_HI] = resume[1];
    frames[frame + FRAME_TARGET] = target;
    frames[frame + FRAME_LOCALS] = locals;
    frames[frame + FRAME_ARGS] = (1 << count) - 1;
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

static int file_bytes(int fd, void *bytes, unsigned int length, int writing)
{
    unsigned char *data = bytes;
    int amount;

    while (length) {
        unsigned int count = length > 512 ? 512 : length;

        amount = writing ? write(fd, data, count) : read(fd, data, count);
        if (amount <= 0) return 1;
        data += amount;
        length -= amount;
    }
    return 0;
}

static void flush_transcript(void)
{
    if (!transcript_size) return;
    if (file_bytes(transcript, transcript_buffer, transcript_size, 1)) {
        close(transcript);
        transcript = -1;
        transcript_failed = 1;
        dynamic[FLAGS2_LOW] &= ~TRANSCRIPT_FLAG;
        fputs("zrun: transcript write failed\n", stderr);
    }
    transcript_size = 0;
}

static void transcript_character(int ch)
{
    if (transcript < 0 || !(dynamic[FLAGS2_LOW] & TRANSCRIPT_FLAG)) return;
    transcript_buffer[transcript_size++] = ch;
    if (transcript_size == sizeof(transcript_buffer)) flush_transcript();
}

static void story_output(int ch)
{
    if (!ch) return;
    if (output_depth) {
        struct output_table *table = &output_tables[output_depth - 1];

        if (table->length >= dynamic_size - table->address - 2) {
            read_error = 1;
            return;
        }
        if (ch == '\n') ch = 13;
        if (ch < 0 || ch > 255) ch = '?';
        dynamic[table->address + 2 + table->length++] = ch;
        return;
    }
    if (ch == 13) ch = '\n';
    if (ch != '\n' && (ch < 32 || ch > 126)) ch = '?';
    if (screen_output) putchar(ch);
    transcript_character(ch);
}

static int select_output(int stream, unsigned int address)
{
    struct output_table *table;

    switch (stream) {
    case 0:
        break;
    case 1: case -1:
        screen_output = stream == 1;
        break;
    case 2: case -2:
        if (dynamic_size) {
            dynamic[FLAGS2_LOW] &= ~TRANSCRIPT_FLAG;
            if (stream == 2 && transcript >= 0)
                dynamic[FLAGS2_LOW] |= TRANSCRIPT_FLAG;
        }
        break;
    case 3:
        if (output_depth == MEMORY_STREAMS || address < 64 ||
            address >= dynamic_size || dynamic_size - address < 2) return 1;
        table = &output_tables[output_depth++];
        table->address = address;
        table->length = 0;
        break;
    case -3:
        if (output_depth) {
            table = &output_tables[--output_depth];
            return story_store(table->address, table->length, 1);
        }
        break;
    default:
        return 1;
    }
    return 0;
}

static int finish_story(int status)
{
    flush_transcript();
    if (transcript >= 0 && close(transcript)) {
        fputs("zrun: transcript close failed\n", stderr);
        transcript_failed = 1;
    }
    return status || transcript_failed;
}

static unsigned long decode_bytes(const unsigned char *bytes, int count)
{
    unsigned long result = 0;

    while (count--) result = (result << 8) | *bytes++;
    return result;
}

static void encode_bytes(unsigned char *bytes, int count, unsigned long value)
{
    while (count) {
        bytes[--count] = value;
        value >>= 8;
    }
}

static int seek_file(int fd, unsigned long position, int origin)
{
    int words[2];

    position_words(position, words);
    return lseek32(fd, words, origin);
}

static int story_checksum(unsigned long end, unsigned int *result)
{
    unsigned char bytes[STORY_PAGE_BYTES];
    unsigned long remaining;
    unsigned int checksum = 0, count, i;

    if (end < 64 || end > story_size || seek_file(story, 64, SEEK_SET)) return 1;
    remaining = end - 64;
    while (remaining) {
        count = remaining < sizeof(bytes) ? (unsigned int)remaining : sizeof(bytes);
        if (file_bytes(story, bytes, count, 0)) return 1;
        for (i = 0; i < count; ++i) checksum += bytes[i];
        remaining -= count;
    }
    *result = checksum;
    return 0;
}

static int identify_story(void)
{
    unsigned int checksum;

    if (story_id_ready) return 0;
    if (story_checksum(story_size, &checksum)) return 1;
    encode_bytes(story_id + 8, 2, checksum);
    story_id_ready = 1;
    return 0;
}

static int write_chunk(int fd, const char *id, unsigned long size)
{
    unsigned char bytes[8];

    memcpy(bytes, id, 4);
    encode_bytes(bytes + 4, 4, size);
    return file_bytes(fd, bytes, sizeof(bytes), 1);
}

static int stack_words(int fd, int *words, int count, int writing)
{
    unsigned char bytes[64];
    const int capacity = sizeof(bytes) / 2;
    int n, i;

    while (count > 0) {
        n = count > capacity ? capacity : count;
        if (writing) {
            for (i = 0; i < n; ++i) encode_bytes(bytes + 2 * i, 2, (unsigned int)words[i]);
        }
        if (file_bytes(fd, bytes, 2 * n, writing)) return 1;
        if (!writing) {
            for (i = 0; i < n; ++i) words[i] = (int)decode_bytes(bytes + 2 * i, 2);
        }
        words += n;
        count -= n;
    }
    return 0;
}

static int save_stacks(int fd, int *memory)
{
    unsigned char header[8] = {0};
    int current = -1, next = 0, base = 0, depth, count, locals;

    for (;;) {
        depth = next == frame_end ? stack_depth : frames[next + FRAME_DEPTH];
        count = depth - base;
        locals = 0;
        if (current >= 0) {
            encode_bytes(header, 3, story_position(frames + current + FRAME_PC_LO));
            locals = frames[current + FRAME_LOCALS];
            header[3] = locals;
            header[4] = frames[current + FRAME_TARGET];
            header[5] = frames[current + FRAME_ARGS];
        }
        encode_bytes(header + 6, 2, count);
        if (file_bytes(fd, header, sizeof(header), 1) ||
            (locals && stack_words(fd, frames + current + FRAME_WORDS, locals, 1)) ||
            stack_words(fd, memory + base, count, 1)) return 1;
        if (next == frame_end) return 0;
        current = next;
        next += FRAME_WORDS + frames[current + FRAME_LOCALS];
        base = depth;
    }
}

struct cmem_output {
    int fd;
    unsigned int used;
    unsigned long size;
    unsigned char bytes[STORY_PAGE_BYTES];
};

static int flush_cmem(struct cmem_output *output)
{
    if (output->fd >= 0 && file_bytes(output->fd, output->bytes, output->used, 1)) return 1;
    output->size += output->used;
    output->used = 0;
    return 0;
}

static int put_cmem(struct cmem_output *output, unsigned char byte)
{
    output->bytes[output->used++] = byte;
    return output->used == sizeof(output->bytes) && flush_cmem(output);
}

/* Count or write the XOR delta against the story's original bytes. */
static int encode_cmem(int fd, unsigned long *size)
{
    struct cmem_output output;
    unsigned char original[STORY_PAGE_BYTES];
    unsigned int offset = 0, unchanged = 0, count, i, run;
    unsigned char delta;

    output.fd = fd;
    output.used = 0;
    output.size = 0;
    if (seek_file(story, 0, SEEK_SET)) return 1;
    while (offset < dynamic_size) {
        count = dynamic_size - offset;
        if (count > sizeof(original)) count = sizeof(original);
        if (file_bytes(story, original, count, 0)) return 1;
        for (i = 0; i < count; ++i) {
            delta = original[i] ^ dynamic[offset++];
            if (!delta) {
                ++unchanged;
                continue;
            }
            while (unchanged) {
                run = unchanged > 256 ? 256 : unchanged;
                if (put_cmem(&output, 0) || put_cmem(&output, run - 1)) return 1;
                unchanged -= run;
            }
            if (put_cmem(&output, delta)) return 1;
        }
    }
    /* The format implies a zero delta for the untouched tail. */
    if (flush_cmem(&output)) return 1;
    *size = output.size;
    return 0;
}

static int write_save(int fd, int *memory)
{
    unsigned char header[14] = {0}, format[] = "IFZS";
    unsigned long stack_size = 8 + 2 * stack_depth;
    unsigned long memory_size, encoded_size;
    int compressed, offset;

    for (offset = 0; offset < frame_end; offset += FRAME_WORDS + frames[offset + FRAME_LOCALS])
        stack_size += 8 + 2 * frames[offset + FRAME_LOCALS];
    if (encode_cmem(-1, &memory_size)) return 1;
    compressed = memory_size < dynamic_size;
    if (!compressed) memory_size = dynamic_size;
    memcpy(header, story_id, sizeof(story_id));
    encode_bytes(header + 10, 3, cursor);
    if (write_chunk(fd, "FORM", 4 + 8 + sizeof(header) + 8 + memory_size + (memory_size & 1) + 8 + stack_size) ||
        file_bytes(fd, format, 4, 1) || write_chunk(fd, "IFhd", 13) ||
        file_bytes(fd, header, sizeof(header), 1) ||
        write_chunk(fd, compressed ? "CMem" : "UMem", memory_size)) return 1;
    if (compressed) {
        if (encode_cmem(fd, &encoded_size) || encoded_size != memory_size) return 1;
    } else if (file_bytes(fd, dynamic, dynamic_size, 1)) return 1;
    return ((memory_size & 1) && file_bytes(fd, header + 13, 1, 1)) ||
        write_chunk(fd, "Stks", stack_size) || save_stacks(fd, memory);
}

static int save_game(char *path, int *memory)
{
    unsigned char existing[30];
    char temporary[SAVE_PATH_BYTES];
    const char *slash = strrchr(path, '/');
    size_t directory = slash ? (size_t)(slash - path) + 1 : 0;
    int fd, failed;

    if (!dynamic_size || identify_story() || directory + sizeof(".zXXXXXX") > sizeof(temporary)) return 1;
    fd = open(path, O_RDONLY);
    if (fd >= 0) {
        failed = file_bytes(fd, existing, sizeof(existing), 0) ||
            memcmp(existing, "FORM", 4) || memcmp(existing + 8, "IFZSIFhd", 8) ||
            memcmp(existing + 20, story_id, sizeof(story_id));
        close(fd);
        if (failed) return 1;
    }
    memcpy(temporary, path, directory);
    memcpy(temporary + directory, ".zXXXXXX", sizeof(".zXXXXXX"));
    fd = mkstemp(temporary);
    if (fd < 0) return 1;
    failed = write_save(fd, memory);
    if (close(fd)) failed = 1;
    if (!failed && !rename(temporary, path)) return 0;
    unlink(temporary);
    return 1;
}

struct save_layout {
    unsigned long memory_at, memory_size, stack_at, stack_size, resume_at;
    int compressed;
};

/* Validate the run lengths before loading the original bytes and applying the delta. */
static int decode_cmem(int fd, unsigned long length, int apply)
{
    unsigned char bytes[STORY_PAGE_BYTES];
    unsigned int offset = 0, count, i, run;
    int run_pending = 0;

    if (apply && (seek_file(story, 0, SEEK_SET) || file_bytes(story, dynamic, dynamic_size, 0))) return 1;
    while (length) {
        count = length > sizeof(bytes) ? sizeof(bytes) : (unsigned int)length;
        if (file_bytes(fd, bytes, count, 0)) return 1;
        for (i = 0; i < count; ++i) {
            if (run_pending) {
                run = (unsigned int)bytes[i] + 1;
                if (run > dynamic_size - offset) return 1;
                offset += run;
                run_pending = 0;
            } else if (bytes[i]) {
                if (offset == dynamic_size) return 1;
                if (apply) dynamic[offset] ^= bytes[i];
                ++offset;
            } else run_pending = 1;
        }
        length -= count;
    }
    return run_pending;
}

static int read_stacks(int fd, unsigned long length, int *memory)
{
    static const unsigned char dummy[6];
    unsigned char header[8];
    unsigned long pc;
    unsigned int count, locals;
    int *record;
    int first = 1, saved_frame = -1, end = 0, base = 0, depth = 0;

    while (length >= sizeof(header)) {
        if (file_bytes(fd, header, sizeof(header), 0)) return 1;
        length -= sizeof(header);
        count = (unsigned int)decode_bytes(header + 6, 2);
        locals = header[3];
        if (locals > 15 || count > (unsigned int)(EVAL_WORDS - depth) ||
            2 * (locals + count) > length) return 1;
        if (first) {
            if (memcmp(header, dummy, sizeof(dummy))) return 1;
            first = 0;
        } else {
            pc = decode_bytes(header, 3);
            if (!pc || pc >= story_size || end + FRAME_WORDS + locals > CALL_WORDS ||
                (header[5] & 0x80)) return 1;
            if (memory) {
                record = frames + end;
                record[FRAME_PREV] = saved_frame;
                record[FRAME_BASE] = base;
                record[FRAME_DEPTH] = depth;
                position_words(pc, record + FRAME_PC_LO);
                record[FRAME_TARGET] = header[4];
                record[FRAME_LOCALS] = locals;
                record[FRAME_ARGS] = header[5];
                if (stack_words(fd, record + FRAME_WORDS, locals, 0)) return 1;
            }
            saved_frame = end;
            end += FRAME_WORDS + locals;
            base = depth;
        }
        if (memory) {
            if (stack_words(fd, memory + depth, count, 0)) return 1;
        } else if (seek_file(fd, 2 * (locals + count), SEEK_CUR)) return 1;
        depth += count;
        length -= 2 * (locals + count);
    }
    if (first || length) return 1;
    if (memory) {
        frame = saved_frame;
        frame_end = end;
        stack_base = base;
        stack_depth = depth;
    }
    return 0;
}

/* Check the chunk bounds and stack before changing the running story. */
static int read_save(int fd, struct save_layout *save)
{
    unsigned char header[13];
    int end[2] = {0, 0};
    unsigned long position = 12, limit, length, data;

    if (lseek32(fd, end, SEEK_END) || seek_file(fd, 0, SEEK_SET) ||
        file_bytes(fd, header, 12, 0) || memcmp(header, "FORM", 4) ||
        memcmp(header + 8, "IFZS", 4)) return 1;
    limit = story_position(end);
    if (limit < 12 || decode_bytes(header + 4, 4) != limit - 8) return 1;
    while (limit - position >= 8) {
        if (seek_file(fd, position, SEEK_SET) || file_bytes(fd, header, 8, 0)) return 1;
        length = decode_bytes(header + 4, 4);
        data = position + 8;
        if (length > limit - data || (length == limit - data && (length & 1))) return 1;
        if (!save->resume_at && !memcmp(header, "IFhd", 4)) {
            if (length < sizeof(header) || file_bytes(fd, header, sizeof(header), 0) ||
                memcmp(header, story_id, sizeof(story_id))) return 1;
            save->resume_at = decode_bytes(header + 10, 3);
            if (!save->resume_at || save->resume_at >= story_size) return 1;
        } else if (!save->memory_at && !memcmp(header, "UMem", 4)) {
            if (!save->resume_at || length != dynamic_size) return 1;
            save->memory_at = data;
            save->memory_size = length;
        } else if (!save->memory_at && !memcmp(header, "CMem", 4)) {
            if (!save->resume_at || decode_cmem(fd, length, 0)) return 1;
            save->memory_at = data;
            save->memory_size = length;
            save->compressed = 1;
        } else if (!save->stack_at && !memcmp(header, "Stks", 4)) {
            if (!save->resume_at || read_stacks(fd, length, NULL)) return 1;
            save->stack_at = data;
            save->stack_size = length;
        }
        position = data + length + (length & 1);
    }
    return position != limit || !save->memory_at || !save->stack_at;
}

static int restore_game(const char *path, int *memory)
{
    struct save_layout save = {0};
    int fd, memory_error, flags, failed = 1;

    if (!dynamic_size || identify_story()) return 1;
    fd = open(path, O_RDONLY);
    if (fd >= 0) {
        if (!read_save(fd, &save) && !seek_file(fd, save.memory_at, SEEK_SET)) {
            flags = dynamic[FLAGS2_LOW] & 3;
            memory_error = save.compressed ? decode_cmem(fd, save.memory_size, 1) :
                file_bytes(fd, dynamic, dynamic_size, 0);
            if (memory_error || seek_file(fd, save.stack_at, SEEK_SET) ||
                read_stacks(fd, save.stack_size, memory)) read_error = 1;
            else {
                cursor = save.resume_at;
                dynamic[1] = (dynamic[1] | 0x10) & ~0x60;
                dynamic[FLAGS2_LOW] = (dynamic[FLAGS2_LOW] & ~3) | flags;
                failed = 0;
            }
        }
        close(fd);
    }
    return failed;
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
                    story_output(value | symbol);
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
            if (!symbol) story_output(' ');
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
                } else story_output(alphabet2[symbol - 6]);
            } else story_output((shift ? 'A' : 'a') + symbol - 6);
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

static int console_character(void)
{
    int ch = getchar();

    if (expect_linefeed && ch == '\n') ch = getchar();
    expect_linefeed = ch == '\r';
    return ch;
}

static int checkpoint(int opcode, int *memory)
{
    char path[SAVE_PATH_BYTES];
    unsigned int used = 0;
    int ch, too_long = 0, terminal = isatty(0), failed = 1;

    flush_transcript();
    fputs(opcode == 0xb5 ? "Save file: " : "Restore file: ", stdout);
    while ((ch = console_character()) != EOF && ch != '\r' && ch != '\n') {
        if (ch == 8 || ch == 127) {
            if (used) {
                --used;
                if (terminal) fputs("\b \b", stdout);
            }
        } else if (ch >= 32 && ch < 127) {
            if (used == sizeof(path) - 1) too_long = 1;
            else {
                path[used++] = ch;
                if (terminal) putchar(ch);
            }
        }
    }
    putchar('\n');
    path[used] = '\0';
    if (used && !too_long)
        failed = opcode == 0xb5 ? save_game(path, memory) : restore_game(path, memory);
    return read_error || branch(!failed, memory);
}

static int read_input(unsigned int text, unsigned int parse)
{
    unsigned int used = 0, capacity, i;
    int ch, terminal = screen_output && isatty(0);

    if (text >= dynamic_size) return 1;
    capacity = dynamic[text];
    if (capacity < 2 || capacity >= dynamic_size - text) return 1;
    flush_transcript();
    for (;;) {
        ch = console_character();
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
        dynamic[text + ++used] = ch;
    }
    if (ch == EOF && !used) {
        stopped = 1;
        return 0;
    }
    for (i = 1; i <= used; i++) {
        ch = dynamic[text + i];
        transcript_character(ch);
        if (ch >= 'A' && ch <= 'Z') dynamic[text + i] = ch + 'a' - 'A';
    }
    story_output('\n');
    dynamic[text + used + 1] = 0;
    return parse_input(text, used, parse);
}

int main(int argc, char **argv)
{
    const char *transcript_path = NULL;
    unsigned char header[64];
    unsigned int initial_pc;
    int resume[2];
    int memory[EVAL_WORDS], opcode, kind, operand, high, types;

    if (argc == 4 && !strcmp(argv[1], "-t")) transcript_path = argv[2];
    else if (argc != 2) {
        puts("usage: zrun [-t TRANSCRIPT] STORY");
        return 1;
    }
    story = open(argv[argc - 1], O_RDONLY);
    if (story < 0 || file_bytes(story, header, sizeof(header), 0) || header[0] != 3) {
        puts("zrun: expected a version 3 story");
        return 1;
    }
    resume[0] = 0;
    resume[1] = 0;
    if (lseek32(story, resume, SEEK_END)) return 1;
    story_size = story_position(resume);
    if (story_size < 64 || story_size > 131072UL) return 1;
    memcpy(story_id, header + 2, 2);
    memcpy(story_id + 2, header + 18, 6);
    memcpy(story_id + 8, header + 28, 2);
    story_id_ready = header[28] || header[29];
    abbreviations = (header[24] << 8) | header[25];
    dictionary_at = (header[8] << 8) | header[9];
    objects_at = (header[10] << 8) | header[11];
    globals_at = (header[12] << 8) | header[13];
    initial_pc = decode_bytes(header + 6, 2);
    if (start_story(decode_bytes(header + 14, 2), initial_pc)) {
        puts("zrun: cannot load dynamic memory");
        return 1;
    }
    if (transcript_path) {
        if (dynamic_size)
            transcript = open(transcript_path, O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (transcript < 0) {
            fputs("zrun: cannot create transcript\n", stderr);
            return 1;
        }
        dynamic[FLAGS2_LOW] |= TRANSCRIPT_FLAG;
    }
    if (globals_at >= 64 && globals_at <= dynamic_size &&
        dynamic_size - globals_at >= 2 * GLOBAL_WORDS) globals_present = 1;
    while (!stopped) {
        opcode = read_byte();
        if (read_error) break;
        if (opcode == 0xba) return finish_story(0);
        if (opcode == 0xbc) continue;
        if (opcode == 0xb7) {
            if (start_story(dynamic_size, initial_pc)) break;
            continue;
        }
        if (opcode == 0xbd) {
            unsigned int checksum;
            int valid = !story_checksum(2 * decode_bytes(header + 26, 2), &checksum) &&
                checksum == (unsigned int)decode_bytes(header + 28, 2);

            if (branch(valid, memory)) break;
            continue;
        }
        if (opcode == 0xb5 || opcode == 0xb6) {
            if (checkpoint(opcode, memory)) break;
            continue;
        }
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
        if (opcode == 0xf3) {
            types = read_byte();
            if ((types >> 6) == 3 || (types & 15) != 15) break;
            operand = read_operand(types >> 6, memory);
            kind = (types >> 4) & 3;
            high = kind == 3 ? 0 : read_operand(kind, memory);
            if (read_error || select_output(operand, high)) break;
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
            story_output('\n');
            if (return_value(1, memory)) break;
            continue;
        }
        if (opcode == 0xb2) {
            if (print_text(1)) break;
            continue;
        }
        if (opcode == 0xbb) {
            story_output('\n');
            continue;
        }
        if (opcode == 0xb4) continue;
        if (opcode >= 0xe5 && opcode <= 0xe9) {
            kind = read_byte();
            if ((kind & 63) != 63 || kind == 255) break;
            operand = read_operand(kind >> 6, memory);
            if (read_error) break;
            if (opcode == 0xe5) story_output(operand);
            else if (opcode == 0xe6) {
                char number[7], *digit = number;

                snprintf(number, sizeof(number), "%d", operand);
                while (*digit) story_output(*digit++);
            }
            else if (opcode == 0xe7) {
                high = read_byte();
                if (read_error || save_value(high, random_number(operand), memory)) break;
            } else if (opcode == 0xe8) {
                if (push_word(memory, operand)) break;
            } else {
                if (stack_depth <= stack_base) break;
                high = memory[--stack_depth];
                if (write_variable(operand, high, memory)) break;
            }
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
        if (opcode < 0xb0 && ((kind >= 0x80 && kind <= 0x87) || kind >= 0x89)) {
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
            } else if (kind == 0x8e || kind == 0x8f) {
                high = read_byte();
                operand = kind == 0x8e ? variable_value(operand, memory) : ~operand;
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
        return finish_story(1);
    }
    if (stopped) return finish_story(0);
    puts("zrun: incomplete or invalid story data");
    return finish_story(1);
}
