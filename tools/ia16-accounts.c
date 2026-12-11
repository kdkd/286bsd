#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PASSWD_FIELDS 7
#define GROUP_FIELDS 4

struct account_record {
    char text[256];
    char *fields[PASSWD_FIELDS];
    size_t bytes;
    unsigned int id;
    unsigned int gid;
};

static int parse_id(const char *text, unsigned int *id)
{
    unsigned int number = 0, digit;
    unsigned int maximum = (unsigned int)-1;

    if (!*text) return 0;
    while (*text) {
        digit = (unsigned int)(*text++ - '0');
        if (digit > 9 || number > (maximum - digit) / 10) return 0;
        number = number * 10 + digit;
    }
    *id = number;
    return 1;
}

static int parse_record(struct account_record *record, unsigned int count)
{
    char *next = record->text;
    unsigned int i;

    if (!*next || *next == '#') return 0;
    for (i = 0; i < count; ++i) {
        record->fields[i] = strsep(&next, ":");
        if (!record->fields[i]) return 0;
    }
    if (next || !*record->fields[0] || !parse_id(record->fields[2], &record->id))
        return 0;
    return count == GROUP_FIELDS || parse_id(record->fields[3], &record->gid);
}

static int lookup_record(const char *path, unsigned int count, const char *name,
    unsigned int id, struct account_record *record)
{
    FILE *file = fopen(path, "r");
    size_t length;
    int ch, status;

    record->bytes = 0;
    if (!file) return EIO;
    while (fgets(record->text, sizeof(record->text), file)) {
        length = strlen(record->text);
        if (length == sizeof(record->text) - 1 && record->text[length - 1] != '\n') {
            ch = fgetc(file);
            if (ch != EOF && ch != '\n') {
                do {
                    ch = fgetc(file);
                } while (ch != EOF && ch != '\n');
                continue;
            }
        }
        while (length && (record->text[length - 1] == '\r' ||
            record->text[length - 1] == '\n')) --length;
        record->text[length] = 0;
        if (!parse_record(record, count)) continue;
        if (name ? strcmp(name, record->fields[0]) != 0 : record->id != id)
            continue;
        record->bytes = length + 1;
        break;
    }
    status = ferror(file) ? EIO : 0;
    fclose(file);
    return status;
}

static void copy_record(char *buffer, struct account_record *record,
    unsigned int count)
{
    unsigned int i;

    memcpy(buffer, record->text, record->bytes);
    for (i = 0; i < count; ++i)
        record->fields[i] = buffer + (record->fields[i] - record->text);
}

static int passwd_lookup(const char *name, uid_t uid, struct passwd *entry,
    char *buffer, size_t capacity, struct passwd **result)
{
    struct account_record record;
    int status;

    *result = NULL;
    status = lookup_record("/etc/passwd", PASSWD_FIELDS, name, uid, &record);
    if (status || !record.bytes) return status;
    if (record.bytes > capacity) return ERANGE;
    copy_record(buffer, &record, PASSWD_FIELDS);
    entry->pw_name = record.fields[0];
    entry->pw_passwd = record.fields[1];
    entry->pw_uid = record.id;
    entry->pw_gid = record.gid;
    entry->pw_change = 0;
    entry->pw_class = buffer + record.bytes - 1;
    entry->pw_gecos = record.fields[4];
    entry->pw_dir = record.fields[5];
    entry->pw_shell = record.fields[6];
    entry->pw_expire = 0;
    entry->pw_fields = 0x01cf;   /* Fields present in the public passwd file. */
    *result = entry;
    return 0;
}

static int group_lookup(const char *name, gid_t gid, struct group *entry,
    char *buffer, size_t capacity, struct group **result)
{
    struct account_record record;
    char *scan, *member;
    char **members;
    size_t count = 0, offset, index;
    unsigned int fresh = 1;
    int status;

    *result = NULL;
    status = lookup_record("/etc/group", GROUP_FIELDS, name, gid, &record);
    if (status || !record.bytes) return status;
    if (record.bytes > capacity) return ERANGE;
    for (scan = record.fields[3]; *scan; ++scan) {
        if (fresh && *scan != ',') ++count;
        fresh = *scan == ',';
    }
    offset = record.bytes;
    index = (size_t)(buffer + offset) % sizeof(char *);
    if (index) offset += sizeof(char *) - index;
    if (offset + (count + 1) * sizeof(char *) > capacity) return ERANGE;
    copy_record(buffer, &record, GROUP_FIELDS);
    members = (char **)(buffer + offset);
    scan = record.fields[3];
    index = 0;
    while ((member = strsep(&scan, ",")) != NULL) {
        if (*member) members[index++] = member;
    }
    members[index] = NULL;
    entry->gr_name = record.fields[0];
    entry->gr_passwd = record.fields[1];
    entry->gr_gid = record.id;
    entry->gr_mem = members;
    *result = entry;
    return 0;
}

int getpwnam_r(const char *name, struct passwd *entry, char *buffer,
    size_t capacity, struct passwd **result)
{
    return passwd_lookup(name, 0, entry, buffer, capacity, result);
}

int getpwuid_r(uid_t uid, struct passwd *entry, char *buffer, size_t capacity,
    struct passwd **result)
{
    return passwd_lookup(NULL, uid, entry, buffer, capacity, result);
}

int getgrnam_r(const char *name, struct group *entry, char *buffer,
    size_t capacity, struct group **result)
{
    return group_lookup(name, 0, entry, buffer, capacity, result);
}

int getgrgid_r(gid_t gid, struct group *entry, char *buffer, size_t capacity,
    struct group **result)
{
    return group_lookup(NULL, gid, entry, buffer, capacity, result);
}

static struct passwd *passwd_static(const char *name, uid_t uid)
{
    static struct passwd entry;
    static char buffer[160];
    struct passwd *result;
    int status = passwd_lookup(name, uid, &entry, buffer, sizeof(buffer), &result);

    if (status) errno = status;
    return result;
}

static struct group *group_static(const char *name, gid_t gid)
{
    static struct group entry;
    static char buffer[160];
    struct group *result;
    int status = group_lookup(name, gid, &entry, buffer, sizeof(buffer), &result);

    if (status) errno = status;
    return result;
}

struct passwd *getpwnam(const char *name)
{
    return passwd_static(name, 0);
}

struct passwd *getpwuid(uid_t uid)
{
    return passwd_static(NULL, uid);
}

struct group *getgrnam(const char *name)
{
    return group_static(name, 0);
}

struct group *getgrgid(gid_t gid)
{
    return group_static(NULL, gid);
}
