#include <dirent.h>
#include <errno.h>
#include <fts.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct bsd_fts {
    FTSENT root_parent;
    FTSENT *current, *children;
    int (*compare)(const FTSENT **, const FTSENT **);
    int options, names_only, error;
    char cwd[PATH_MAX];
};

static int
dot_name(const char *name)
{
    return !strcmp(name, ".") || !strcmp(name, "..");
}

static void
free_list(FTSENT *entry)
{
    while (entry) {
        FTSENT *next = entry->fts_link;
        free(entry);
        entry = next;
    }
}

static FTSENT *
sort_list(FTS *tree, FTSENT *head)
{
    FTSENT *half, *fast, *right, *sorted, **tail;

    if (!tree->compare || !head || !head->fts_link)
        return head;
    half = head;
    for (fast = head->fts_link; fast && fast->fts_link;
         fast = fast->fts_link->fts_link)
        half = half->fts_link;
    right = half->fts_link;
    half->fts_link = NULL;
    head = sort_list(tree, head);
    right = sort_list(tree, right);
    tail = &sorted;
    while (head && right) {
        const FTSENT *a = head, *b = right;
        FTSENT **first = tree->compare(&a, &b) <= 0 ? &head : &right;
        *tail = *first;
        tail = &(*tail)->fts_link;
        *first = *tail;
    }
    *tail = head ? head : right;
    return sorted;
}

static FTSENT *
new_entry(FTS *tree, FTSENT *parent, const char *path, const char *name,
    size_t namelen)
{
    size_t pathlen = strlen(path), prefix = 0;
    FTSENT *entry;

    if (*path && *path != '/')
        prefix = strlen(tree->cwd);
    entry = calloc(1, sizeof(*entry) + namelen + prefix + pathlen + 1);
    if (!entry) {
        errno = ENOMEM;
        return NULL;
    }
    entry->fts_parent = parent;
    entry->fts_level = parent->fts_level + 1;
    entry->fts_namelen = namelen;
    entry->fts_pathlen = pathlen;
    entry->fts_instr = FTS_NOINSTR;
    memcpy(entry->fts_name, name, namelen);
    /* The display path is a suffix of the absolute access path. */
    entry->fts_accpath = entry->fts_name + namelen + 1;
    entry->fts_path = entry->fts_accpath + prefix;
    memcpy(entry->fts_accpath, tree->cwd, prefix);
    memcpy(entry->fts_path, path, pathlen + 1);
    return entry;
}

static void
classify(FTSENT *entry)
{
    entry->fts_errno = 0;
    entry->fts_statp = NULL;
    errno = 0;
    if (!*entry->fts_path)
        errno = ENOENT;
    else if (strlen(entry->fts_accpath) >= PATH_MAX)
        errno = ENAMETOOLONG;
    else if (stat(entry->fts_accpath, &entry->_fts_stat) && !errno)
        errno = EIO;
    if (errno) {
        entry->fts_info = FTS_NS;
        entry->fts_errno = errno;
        return;
    }
    entry->fts_statp = &entry->_fts_stat;
    if (S_ISDIR(entry->_fts_stat.st_mode))
        entry->fts_info = entry->fts_level > FTS_ROOTLEVEL &&
            dot_name(entry->fts_name) ? FTS_DOT : FTS_D;
    else if (S_ISREG(entry->_fts_stat.st_mode))
        entry->fts_info = FTS_F;
    else
        entry->fts_info = FTS_DEFAULT;
}

static FTSENT *
read_children(FTS *tree, int names_only, int *error_info)
{
    FTSENT *parent = tree->current, *head = NULL, **tail = &head, *entry;
    struct dirent *de;
    DIR *dir;
    char path[PATH_MAX + MAXNAMLEN + 1];
    size_t prefix = parent->fts_pathlen;
    int failure;

    errno = 0;
    *error_info = FTS_DNR;
    dir = opendir(parent->fts_accpath);
    if (!dir) {
        if (!errno)
            errno = EIO;
        return NULL;
    }
    *error_info = FTS_ERR;
    memcpy(path, parent->fts_path, prefix);
    if (path[prefix - 1] != '/')
        path[prefix++] = '/';
    for (;;) {
        errno = 0;
        de = readdir(dir);
        if (!de)
            break;
        if (!(tree->options & FTS_SEEDOT) && dot_name(de->d_name))
            continue;
        memcpy(path + prefix, de->d_name, de->d_namlen + 1);
        entry = new_entry(tree, parent, path, de->d_name, de->d_namlen);
        if (!entry)
            break;
        if (names_only || ((tree->options & FTS_NOSTAT) &&
            (de->d_type == DT_REG || de->d_type == DT_CHR)))
            entry->fts_info = FTS_NSOK;
        else
            classify(entry);
        *tail = entry;
        tail = &entry->fts_link;
    }
    failure = errno;
    if (closedir(dir) && !failure)
        failure = EIO;
    if (failure) {
        free_list(head);
        errno = failure;
        return NULL;
    }
    head = sort_list(tree, head);
    errno = 0;
    return head;
}

FTS *
fts_open(char *const *paths, int options,
    int (*compare)(const FTSENT **, const FTSENT **))
{
    const char *path, *name, *end;
    FTS *tree;
    FTSENT *entry, **tail;
    size_t len;
    int failure;

    if (!paths || (options & ~0xff) ||
        ((options & FTS_PHYSICAL) && (options & FTS_LOGICAL))) {
        errno = EINVAL;
        return NULL;
    }
    if (options & (FTS_XDEV | FTS_WHITEOUT)) {
        errno = ENOSYS;
        return NULL;
    }
    tree = calloc(1, sizeof(*tree));
    if (!tree) {
        errno = ENOMEM;
        return NULL;
    }
    tree->options = options;
    tree->compare = compare;
    tree->root_parent.fts_level = FTS_ROOTPARENTLEVEL;
    tree->root_parent.fts_info = FTS_INIT;
    tree->current = &tree->root_parent;
    tail = &tree->children;
    for (; (path = *paths) != NULL; ++paths) {
        len = strlen(path);
        if (len >= PATH_MAX) {
            errno = ENAMETOOLONG;
            goto failed;
        }
        if (*path && *path != '/' && !*tree->cwd) {
            if (!getcwd(tree->cwd, sizeof(tree->cwd)))
                goto failed;
            len = strlen(tree->cwd);
            if (len && tree->cwd[len - 1] != '/') {
                if (len + 1 >= sizeof(tree->cwd)) {
                    errno = ENAMETOOLONG;
                    goto failed;
                }
                tree->cwd[len] = '/';
            }
        }
        end = path + strlen(path);
        while (end > path + 1 && end[-1] == '/')
            --end;
        name = end;
        while (name > path && name[-1] != '/')
            --name;
        if (name == end && end > path)
            --name;
        entry = new_entry(tree, &tree->root_parent, path, name, end - name);
        if (!entry)
            goto failed;
        classify(entry);
        *tail = entry;
        tail = &entry->fts_link;
    }
    tree->children = sort_list(tree, tree->children);
    errno = 0;
    return tree;

failed:
    failure = errno;
    fts_close(tree);
    errno = failure;
    return NULL;
}

FTSENT *
fts_children(FTS *tree, int instr)
{
    int error_info;

    if (instr != 0 && instr != FTS_NAMEONLY) {
        errno = EINVAL;
        return NULL;
    }
    errno = tree->error;
    if (!tree->current || tree->error)
        return NULL;
    if (tree->current == &tree->root_parent)
        return tree->children;
    if (tree->current->fts_info != FTS_D)
        return NULL;
    free_list(tree->children);
    tree->names_only = instr == FTS_NAMEONLY;
    tree->children = read_children(tree, tree->names_only, &error_info);
    return tree->children;
}

FTSENT *
fts_read(FTS *tree)
{
    FTSENT *entry = tree->current, *next, *parent;
    int instr, error_info = FTS_ERR;

    errno = tree->error;
    if (!entry || tree->error)
        return NULL;
    if (entry == &tree->root_parent)
        goto descend;
    instr = entry->fts_instr;
    entry->fts_instr = FTS_NOINSTR;
    if (instr == FTS_AGAIN) {
        free_list(tree->children);
        tree->children = NULL;
        classify(entry);
        return entry;
    }
    if (entry->fts_info == FTS_D) {
        if (tree->names_only || instr == FTS_SKIP) {
            free_list(tree->children);
            tree->children = NULL;
            tree->names_only = 0;
        }
        if (instr != FTS_SKIP && !tree->children)
            tree->children = read_children(tree, 0, &error_info);
        if (errno == ENOMEM) {
            tree->error = errno;
            return NULL;
        }
        if (tree->children)
            goto descend;
        entry->fts_errno = errno;
        entry->fts_info = errno ? error_info : FTS_DP;
        return entry;
    }
    next = entry->fts_link;
    parent = entry->fts_parent;
    free(entry);
    goto advance;

descend:
    next = tree->children;
    parent = entry;
    tree->children = NULL;

advance:
    while (next && next->fts_instr == FTS_SKIP) {
        entry = next;
        next = next->fts_link;
        free(entry);
    }
    if (!next && parent != &tree->root_parent) {
        parent->fts_info = FTS_DP;
        next = parent;
    }
    return tree->current = next;
}

int
fts_set(FTS *tree, FTSENT *entry, int instr)
{
    (void)tree;
    if (instr < 0 || instr > FTS_SKIP) {
        errno = EINVAL;
        return 1;
    }
    entry->fts_instr = instr ? instr : FTS_NOINSTR;
    return 0;
}

int
fts_close(FTS *tree)
{
    FTSENT *entry = tree->current, *parent;

    free_list(tree->children);
    while (entry && entry != &tree->root_parent) {
        parent = entry->fts_parent;
        free_list(entry);
        entry = parent;
    }
    free(tree);
    return 0;
}
