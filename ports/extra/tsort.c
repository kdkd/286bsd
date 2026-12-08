#include <ctype.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define NODES 32
#define NAME_BYTES 16
#define ARCS 96
#define REMOVED 127

static int nodes;
static int arcs;

static int diagnostic(char *message, int status)
{
    write(2, message, strlen(message));
    write(2, "\r\n", 2);
    return status;
}

static int intern(char *names, char *word)
{
    int node;

    for (node = 0; node < nodes; node++)
        if (!strcmp(&names[node * NAME_BYTES], word)) return node;
    if (nodes == NODES) return -1;
    strcpy(&names[nodes * NAME_BYTES], word);
    return nodes++;
}

static int add_arc(char *edges, char *degree, int from, int to)
{
    int arc;

    if (from == to) return 0;
    for (arc = 0; arc < arcs; arc++)
        if (edges[2 * arc] == from && edges[2 * arc + 1] == to) return 0;
    if (arcs == ARCS) return 1;
    edges[2 * arcs] = from;
    edges[2 * arcs + 1] = to;
    arcs++;
    degree[to] = degree[to] + 1;
    return 0;
}

static int read_graph(int fd, char *names, char *edges, char *degree)
{
    char block[128];
    char word[NAME_BYTES];
    int size, at, ch, used = 0, from = -1, to;

    do {
        size = read(fd, block, sizeof(block));
        if (size < 0) return diagnostic("tsort: read error", 1);
        for (at = 0; at < size || (!size && used); at++) {
            ch = size ? block[at] : ' ';
            if (isspace(ch)) {
                if (used) {
                    word[used] = 0;
                    used = 0;
                    to = intern(names, word);
                    if (to < 0) return diagnostic("tsort: too many nodes", 1);
                    if (from < 0) from = to;
                    else {
                        if (add_arc(edges, degree, from, to))
                            return diagnostic("tsort: too many arcs", 1);
                        from = -1;
                    }
                }
            } else {
                if (!ch || used == NAME_BYTES - 1)
                    return diagnostic("tsort: invalid node name", 1);
                    word[used] = ch;
                    used++;
            }
        }
    } while (size);
    if (from >= 0) return diagnostic("tsort: unpaired node", 1);
    return 0;
}

static int break_cycle(char *edges, char *degree)
{
    int node = 0, step, arc, from;

    while (degree[node] == REMOVED) node++;
    /* Following incoming arcs for N steps leads into a cycle. */
    for (step = 0; step <= nodes; step++) {
        for (arc = 0; arc < arcs; arc++) {
            from = edges[2 * arc];
            if (from != REMOVED && degree[from] != REMOVED &&
                edges[2 * arc + 1] == node) break;
        }
        if (arc == arcs) return 1;
        if (step != nodes) node = from;
    }
    edges[2 * arc] = REMOVED;
    degree[node] = degree[node] - 1;
    return 0;
}

static int sort_graph(char *names, char *edges, char *degree, int quiet)
{
    int emitted = 0, node, arc, to, length;
    char *name;

    while (emitted < nodes) {
        for (node = 0; node < nodes && degree[node]; node++) {
        }
        if (node == nodes) {
            if (!quiet) diagnostic("tsort: cycle in data", 0);
            if (break_cycle(edges, degree)) return 1;
            continue;
        }
        name = &names[node * NAME_BYTES];
        length = strlen(name);
        if (write(1, name, length) != length || write(1, "\r\n", 2) != 2)
            return 1;
        degree[node] = REMOVED;
        for (arc = 0; arc < arcs; arc++) {
            to = edges[2 * arc + 1];
            if (edges[2 * arc] == node) degree[to] = degree[to] - 1;
        }
        emitted++;
    }
    return 0;
}

int main(int argc, char **argv)
{
    char names[512];             /* NODES * NAME_BYTES */
    char edges[192];             /* Two bytes per arc. */
    char degree[NODES];
    int arg = 1, quiet = 0, fd = 0, status;

    if (arg < argc && !strcmp(argv[arg], "-q")) {
        quiet = 1;
        arg++;
    }
    if (arg < argc && !strcmp(argv[arg], "--")) arg++;
    else if (arg < argc && argv[arg][0] == '-' && argv[arg][1])
        return diagnostic("usage: tsort [-q] [FILE]", 2);
    if (argc - arg > 1)
        return diagnostic("usage: tsort [-q] [FILE]", 2);
    if (arg < argc && strcmp(argv[arg], "-")) {
        fd = open(argv[arg], O_RDONLY);
        if (fd < 0) return diagnostic("tsort: cannot open input", 1);
    }
    memset(degree, 0, sizeof(degree));
    status = read_graph(fd, names, edges, degree);
    if (fd) close(fd);
    if (status) return status;
    return sort_graph(names, edges, degree, quiet);
}
