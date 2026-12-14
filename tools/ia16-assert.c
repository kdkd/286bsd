#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

void abort(void)
{
    _exit(134);
}

void __ia16_assert(const char *expression, const char *function,
    const char *file, unsigned line)
{
    fprintf(stderr, "Assertion failed: %s, function %s, file %s, line %u.\n",
        expression, function, file, line);
    abort();
}
