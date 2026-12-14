#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PASSWD_FIELDS 7
#define GROUP_FIELDS 4

static FILE *passwd_scan;
static FILE *group_scan;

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

static int read_record(FILE *file, unsigned int count, struct account_record *record)
{
    size_t length;
    int ch;

    record->bytes = 0;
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
        record->bytes = length + 1;
        break;
    }
    return ferror(file) ? EIO : 0;
}

static int lookup_record(const char *path, unsigned int count, const char *name,
    unsigned int id, struct account_record *record)
{
    FILE *file = fopen(path, "r");
    int status;

    if (!file) return EIO;
    while (!(status = read_record(file, count, record)) && record->bytes) {
        if (name ? strcmp(name, record->fields[0]) == 0 : record->id == id)
            break;
    }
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

static int passwd_lookup(FILE *file, const char *name, uid_t uid,
    struct passwd *entry, char *buffer, size_t capacity, struct passwd **result)
{
    struct account_record record;
    int status;

    *result = NULL;
    status = file ? read_record(file, PASSWD_FIELDS, &record) :
        lookup_record("/etc/passwd", PASSWD_FIELDS, name, uid, &record);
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

static int group_lookup(FILE *file, const char *name, gid_t gid,
    struct group *entry, char *buffer, size_t capacity, struct group **result)
{
    struct account_record record;
    char *scan, *member;
    char **members;
    size_t count = 0, offset, index;
    unsigned int fresh = 1;
    int status;

    *result = NULL;
    status = file ? read_record(file, GROUP_FIELDS, &record) :
        lookup_record("/etc/group", GROUP_FIELDS, name, gid, &record);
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
    return passwd_lookup(NULL, name, 0, entry, buffer, capacity, result);
}

int getpwuid_r(uid_t uid, struct passwd *entry, char *buffer, size_t capacity,
    struct passwd **result)
{
    return passwd_lookup(NULL, NULL, uid, entry, buffer, capacity, result);
}

int getgrnam_r(const char *name, struct group *entry, char *buffer,
    size_t capacity, struct group **result)
{
    return group_lookup(NULL, name, 0, entry, buffer, capacity, result);
}

int getgrgid_r(gid_t gid, struct group *entry, char *buffer, size_t capacity,
    struct group **result)
{
    return group_lookup(NULL, NULL, gid, entry, buffer, capacity, result);
}

static struct passwd *passwd_static(FILE *file, const char *name, uid_t uid)
{
    static struct passwd entry;
    static char buffer[160];
    struct passwd *result;
    int status = passwd_lookup(file, name, uid, &entry, buffer, sizeof(buffer), &result);

    if (status) errno = status;
    return result;
}

static struct group *group_static(FILE *file, const char *name, gid_t gid)
{
    static struct group entry;
    static char buffer[160];
    struct group *result;
    int status = group_lookup(file, name, gid, &entry, buffer, sizeof(buffer), &result);

    if (status) errno = status;
    return result;
}

struct passwd *getpwnam(const char *name)
{
    return passwd_static(NULL, name, 0);
}

struct passwd *getpwuid(uid_t uid)
{
    return passwd_static(NULL, NULL, uid);
}

int getlogin_r(char *name, size_t capacity)
{
    struct passwd entry, *result;
    char buffer[160];
    int status = getpwuid_r(getuid(), &entry, buffer, sizeof(buffer), &result);
    size_t length;

    if (status) return status;
    if (!result) return ENOENT;
    length = strlen(entry.pw_name) + 1;
    if (length > capacity) return ERANGE;
    memcpy(name, entry.pw_name, length);
    return 0;
}

char *getlogin(void)
{
    static char name[32];
    int status = getlogin_r(name, sizeof(name));

    if (!status) return name;
    errno = status;
    return NULL;
}

struct group *getgrnam(const char *name)
{
    return group_static(NULL, name, 0);
}

struct group *getgrgid(gid_t gid)
{
    return group_static(NULL, NULL, gid);
}

struct passwd *getpwent(void)
{
    if (!passwd_scan) passwd_scan = fopen("/etc/passwd", "r");
    if (!passwd_scan) return NULL;
    return passwd_static(passwd_scan, NULL, 0);
}

void setpwent(void)
{
    if (passwd_scan && fseek(passwd_scan, 0, SEEK_SET) == 0) clearerr(passwd_scan);
}

void endpwent(void)
{
    if (passwd_scan) fclose(passwd_scan);
    passwd_scan = NULL;
}

struct group *getgrent(void)
{
    if (!group_scan) group_scan = fopen("/etc/group", "r");
    if (!group_scan) return NULL;
    return group_static(group_scan, NULL, 0);
}

void setgrent(void)
{
    if (group_scan && fseek(group_scan, 0, SEEK_SET) == 0) clearerr(group_scan);
}

void endgrent(void)
{
    if (group_scan) fclose(group_scan);
    group_scan = NULL;
}
