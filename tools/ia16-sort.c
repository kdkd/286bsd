#include <stdlib.h>

typedef int (*comparison)(const void *, const void *);

static void swap_elements(unsigned char *a, unsigned char *b, size_t bytes)
{
    unsigned char saved;

    while (bytes != 0) {
        saved = *a;
        *a++ = *b;
        *b++ = saved;
        --bytes;
    }
}

/* Restore a max heap below one element. Leaves start at count / 2. */
static void move_down(unsigned char *base, size_t root, size_t count,
    size_t size, comparison compare)
{
    size_t child;
    unsigned char *a, *b;

    while (root < count / 2) {
        child = root * 2 + 1;
        b = base + child * size;
        if (child + 1 < count && compare(b, b + size) < 0) {
            ++child;
            b += size;
        }
        a = base + root * size;
        if (compare(a, b) >= 0) return;
        swap_elements(a, b, size);
        root = child;
    }
}

void qsort(void *base, size_t count, size_t size, comparison compare)
{
    unsigned char *bytes = base;
    size_t root;

    if (count < 2 || size == 0) return;
    /* Build the heap from the leaves, then move each maximum to the end. */
    root = count / 2;
    while (root != 0) {
        --root;
        move_down(bytes, root, count, size, compare);
    }
    while (count > 1) {
        --count;
        swap_elements(bytes, bytes + count * size, size);
        move_down(bytes, 0, count, size, compare);
    }
}

void *bsearch(const void *key, const void *base, size_t count, size_t size,
    comparison compare)
{
    const unsigned char *first = base;
    const unsigned char *middle;
    size_t lower_count;
    int order;

    while (count != 0) {
        lower_count = count / 2;
        middle = first + lower_count * size;
        order = compare(key, middle);
        if (order == 0) return (void *)middle;
        if (order < 0) {
            count = lower_count;
        } else {
            first = middle + size;
            count -= lower_count + 1;
        }
    }
    return NULL;
}
