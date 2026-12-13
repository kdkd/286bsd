#include <errno.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>

enum control_kind { UTS_STRING, CPU_MODEL, CPU_COUNT, CPU_CLOCK, MEMORY_BYTES };

/* hw.clockrate has a name and a local MIB number in the IA-16 library. */
#define IA16_HW_CLOCKRATE 126

static const struct control {
    const char *name;
    unsigned char group, number, kind, offset;
} controls[] = {
    {"kern.ostype", CTL_KERN, KERN_OSTYPE, UTS_STRING, offsetof(struct utsname, sysname)},
    {"kern.osrelease", CTL_KERN, KERN_OSRELEASE, UTS_STRING, offsetof(struct utsname, release)},
    {"kern.version", CTL_KERN, KERN_VERSION, UTS_STRING, offsetof(struct utsname, version)},
    {"kern.hostname", CTL_KERN, KERN_HOSTNAME, UTS_STRING, offsetof(struct utsname, nodename)},
    {"hw.machine", CTL_HW, HW_MACHINE, UTS_STRING, offsetof(struct utsname, machine)},
    {"hw.machine_arch", CTL_HW, HW_MACHINE_ARCH, UTS_STRING, offsetof(struct utsname, machine)},
    {"hw.model", CTL_HW, HW_MODEL, CPU_MODEL, 0},
    {"hw.ncpu", CTL_HW, HW_NCPU, CPU_COUNT, 0},
    {"hw.clockrate", CTL_HW, IA16_HW_CLOCKRATE, CPU_CLOCK, 0},
    {"hw.physmem", CTL_HW, HW_PHYSMEM, MEMORY_BYTES, 0},
    {NULL, 0, 0, 0, 0},
};

extern unsigned int __bsd286_meminfo(unsigned int);

static int ctl_error(int error)
{
    errno = error;
    return -1;
}

static const struct control *control_byname(const char *name)
{
    const struct control *entry;

    for (entry = controls; entry->name; ++entry)
        if (!strcmp(entry->name, name)) return entry;
    return NULL;
}

static int read_control(const struct control *entry, void *old,
    size_t *oldlen, const void *newvalue)
{
    struct utsname identity;
    const char *text = NULL;
    const void *value = NULL;
    unsigned long bytes;
    int number;
    size_t length;

    if (!entry) return ctl_error(ENOENT);
    if (newvalue) return ctl_error(EPERM);
    if (!oldlen) return old ? ctl_error(EFAULT) : 0;
    switch (entry->kind) {
    case UTS_STRING:
        if (uname(&identity)) return -1;
        text = (const char *)&identity + entry->offset;
        break;
    case CPU_MODEL:
        text = __bsd286_meminfo(3) == 3 ? "i386+ AT" : "80286-compatible AT";
        break;
    case CPU_COUNT:
    case CPU_CLOCK:
        number = entry->kind == CPU_COUNT ? 1 : __bsd286_meminfo(2);
        value = &number;
        length = sizeof(number);
        break;
    case MEMORY_BYTES:
        bytes = (unsigned long)__bsd286_meminfo(1) * 1024UL;
        value = &bytes;
        length = sizeof(bytes);
        break;
    default:
        return ctl_error(ENOENT);
    }
    if (text) {
        value = text;
        length = strlen(text) + 1;
    }
    if (old) {
        if (*oldlen < length) {
            memcpy(old, value, *oldlen);
            return ctl_error(ENOMEM);
        }
        memcpy(old, value, length);
    }
    *oldlen = length;
    return 0;
}

int sysctlbyname(const char *name, void *old, size_t *oldlen,
    const void *newvalue, size_t newlen)
{
    (void)newlen;
    if (!name) return ctl_error(EFAULT);
    return read_control(control_byname(name), old, oldlen, newvalue);
}

int sysctl(const int *mib, unsigned int count, void *old, size_t *oldlen,
    const void *newvalue, size_t newlen)
{
    const struct control *entry;

    (void)newlen;
    if (count != 2) return ctl_error(EINVAL);
    if (!mib) return ctl_error(EFAULT);
    for (entry = controls; entry->name; ++entry)
        if (entry->group == mib[0] && entry->number == mib[1])
            return read_control(entry, old, oldlen, newvalue);
    return ctl_error(ENOENT);
}

int sysctlnametomib(const char *name, int *mib, size_t *count)
{
    const struct control *entry;

    if (!name || !mib || !count) return ctl_error(EFAULT);
    entry = control_byname(name);
    if (!entry) return ctl_error(ENOENT);
    if (*count < 2) return ctl_error(ENOMEM);
    mib[0] = entry->group;
    mib[1] = entry->number;
    *count = 2;
    return 0;
}
