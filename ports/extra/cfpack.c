#include <string.h>
#include <unistd.h>

/* CF boot packets carry up to 31 literals or a match of 3 to 34 bytes
 * within the last 256 bytes. Zero ends the stream.
 */
#define MATCH_BYTES 34
#define IO_BYTES 128

static int history_size;
static int cursor;
static int best_distance;
static int literal_count;
static int input_next, input_end, output_size;
static unsigned char latest[256];
static char output[IO_BYTES];

static int write_all(char *data, int size)
{
    int sent, offset = 0;
    while (offset < size) {
        sent = write(1, &data[offset], size - offset);
        if (sent <= 0) return -1;
        offset += sent;
    }
    return 0;
}

static int write_output(void)
{
    int size = output_size;
    output_size = 0;
    return write_all(output, size);
}

static int emit(char *data, int size)
{
    if (output_size + size > IO_BYTES && write_output() < 0) return -1;
    memcpy(output + output_size, data, size);
    output_size += size;
    return 0;
}

static int flush_literals(char *literals)
{
    int size = literal_count;
    if (!size) return 0;
    literals[0] = size;
    literal_count = 0;
    return emit(literals, size + 1);
}

static int fill(char *ahead, int have)
{
    char *input = ahead + MATCH_BYTES;
    int ready;

    while (have < MATCH_BYTES && input_next >= 0) {
        if (input_next == input_end) {
            input_end = read(0, input, IO_BYTES);
            if (input_end < 0) return -1;
            input_next = input_end ? 0 : -1;
            if (!input_end) break;
        }
        ready = input_end - input_next;
        if (ready > MATCH_BYTES - have) ready = MATCH_BYTES - have;
        memcpy(ahead + have, input + input_next, ready);
        have += ready;
        input_next += ready;
    }
    return have;
}

static int find_match(char *ahead, char *history, char *older, int available)
{
    int length, best = 2;
    int previous = latest[ahead[0] & 255];
    int distance = ((cursor - previous - 1) & 255) + 1;
    int last_distance = 0;

    /* An overwritten link can point forward or to a different byte. */
    while (distance <= history_size && distance > last_distance && history[previous] == ahead[0]) {
        for (length = 1; length < available; length++) {
            if (length < distance) {
                if (history[(previous + length) & 255] != ahead[length]) break;
            } else if (ahead[length - distance] != ahead[length]) break;
        }
        if (length > best) {
            best = length;
            best_distance = distance;
            if (best == available) break;
        }
        last_distance = distance;
        previous = older[previous] & 255;
        distance = ((cursor - previous - 1) & 255) + 1;
    }
    if (best < 3) return 0;
    return best;
}

int main(void)
{
    int used, index, byte, have = 0;
    /* History and its links share a local array slot in the native compiler. */
    char history[512], ahead[MATCH_BYTES + IO_BYTES], literals[32], token[2];
    char *older = history + 256;
    while ((have = fill(ahead, have)) > 0) {
        used = find_match(ahead, history, older, have);
        if (used) {
            if (flush_literals(literals) < 0) return 1;
            token[0] = 0x20 + used - 3;
            token[1] = best_distance - 1;
            if (emit(token, 2) < 0) return 1;
        } else {
            literals[++literal_count] = ahead[0];
            if (literal_count == 31 && flush_literals(literals) < 0) return 1;
            used = 1;
        }
        for (index = 0; index < used; index++) {
            byte = ahead[index] & 255;
            older[cursor] = latest[byte];
            latest[byte] = cursor;
            history[cursor] = ahead[index];
            cursor = (cursor + 1) & 255;
        }
        history_size += used;
        if (history_size > 256) history_size = 256;
        have -= used;
        for (index = 0; index < have; index++) ahead[index] = ahead[index + used];
    }
    if (have < 0 || flush_literals(literals) < 0) return 1;
    token[0] = 0;
    if (emit(token, 1) < 0 || write_output() < 0) return 1;
    return 0;
}
