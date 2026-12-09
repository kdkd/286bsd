#include <unistd.h>

/* CF boot packets carry up to 31 literals or a match of 3 to 34 bytes
 * within the last 256 bytes. Zero ends the stream.
 */
static int count;
static int cursor;
static int best_distance;
static int literal_count;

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

static int flush(char *literals)
{
    int size = literal_count;
    if (!size) return 0;
    literals[0] = size;
    literal_count = 0;
    return write_all(literals, size + 1);
}

static int fill(char *ahead, int have)
{
    int got;
    while (have < 34) {
        got = read(0, &ahead[have], 34 - have);
        if (got < 0) return -1;
        if (!got) break;
        have += got;
    }
    return have;
}

static int find_match(char *ahead, char *history, int available)
{
    int distance, length, previous, best = 2;
    for (distance = 1; distance <= count; distance++) {
        previous = (cursor - distance) & 255;
        for (length = 0; length < available; length++) {
            if (length < distance) {
                if (history[(previous + length) & 255] != ahead[length]) break;
            } else if (ahead[length - distance] != ahead[length]) break;
        }
        if (length <= best) continue;
        best = length;
        best_distance = distance;
        if (best == available) break;
    }
    if (best < 3) return 0;
    return best;
}

int main(void)
{
    int used, index, have = 0;
    char history[256], ahead[34], literals[32], token[2];
    while ((have = fill(ahead, have)) > 0) {
        used = find_match(ahead, history, have);
        if (used) {
            if (flush(literals) < 0) return 1;
            token[0] = 0x20 + used - 3;
            token[1] = best_distance - 1;
            if (write_all(token, 2) < 0) return 1;
        } else {
            literals[++literal_count] = ahead[0];
            if (literal_count == 31 && flush(literals) < 0) return 1;
            used = 1;
        }
        for (index = 0; index < used; index++) {
            history[cursor] = ahead[index];
            cursor = (cursor + 1) & 255;
        }
        count += used;
        if (count > 256) count = 256;
        have -= used;
        for (index = 0; index < have; index++) ahead[index] = ahead[index + used];
    }
    if (have < 0 || flush(literals) < 0) return 1;
    token[0] = 0;
    if (write_all(token, 1) < 0) return 1;
    return 0;
}
