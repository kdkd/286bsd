#include <arpa/inet.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define RECORD_BYTES 160
#define SERVICE_TCP 1
#define SERVICE_UDP 2

struct lookup_result {
    struct addrinfo info;
    struct sockaddr_in address;
};

static int whitespace(char c)
{
    return c == ' ' || (c >= '\t' && c <= '\r');
}

static char *field(char **rest)
{
    char *name = *rest;
    char *end;

    while (whitespace(*name))
        ++name;
    if (!*name || *name == '#')
        return NULL;
    end = name;
    while (*end && !whitespace(*end) && *end != '#')
        ++end;
    *rest = whitespace(*end) ? end + 1 : end;
    *end = 0;
    return name;
}

static int read_record(FILE *file, char *line)
{
    while (fgets(line, RECORD_BYTES, file)) {
        if (strchr(line, '\n') || feof(file))
            return 1;
        /* Discard the rest of an overlong line before parsing another. */
        while (fgets(line, RECORD_BYTES, file) && !strchr(line, '\n'))
            ;
    }
    return 0;
}

static int parse_port(const char *text, unsigned short *port)
{
    unsigned int value = 0;
    unsigned int digit;

    if (!*text)
        return 0;
    do {
        digit = (unsigned int)(*text++ - '0');
        if (digit > 9 || value > (65535U - digit) / 10)
            return 0;
        value = 10 * value + digit;
    } while (*text);
    *port = htons(value);
    return 1;
}

static int service_ports(const char *name, int allowed, int flags,
    unsigned short *ports)
{
    FILE *file;
    char line[RECORD_BYTES];
    char *rest, *service, *entry, *protocol, *alias;
    unsigned short port;
    int type, found = 0;

    if (!name || parse_port(name, &port)) {
        ports[0] = ports[1] = name ? port : 0;
        return allowed;
    }
    if (flags & AI_NUMERICSERV)
        return 0;
    file = fopen("/etc/services", "r");
    if (!file)
        return 0;
    while (found != allowed && read_record(file, line)) {
        rest = line;
        service = field(&rest);
        entry = field(&rest);
        if (!service || !entry)
            continue;
        protocol = strchr(entry, '/');
        if (!protocol)
            continue;
        *protocol++ = 0;
        if (!strcmp(protocol, "tcp"))
            type = SERVICE_TCP;
        else if (!strcmp(protocol, "udp"))
            type = SERVICE_UDP;
        else
            continue;
        if (!(type & allowed) || (type & found) || !parse_port(entry, &port))
            continue;
        alias = service;
        while (alias && strcmp(alias, name))
            alias = field(&rest);
        if (alias) {
            ports[type == SERVICE_UDP] = port;
            found |= type;
        }
    }
    fclose(file);
    return found;
}

static int hosts_address(const char *name, struct in_addr *address,
    char *canonical)
{
    FILE *file = fopen("/etc/hosts", "r");
    char line[RECORD_BYTES];
    char *rest, *number, *first, *alias;
    int found = 0;

    if (!file)
        return 0;
    while (read_record(file, line)) {
        rest = line;
        number = field(&rest);
        first = field(&rest);
        alias = first;
        while (alias && strcasecmp(alias, name))
            alias = field(&rest);
        if (alias && inet_pton(AF_INET, number, address) == 1) {
            strcpy(canonical, first);
            found = 1;
            break;
        }
    }
    fclose(file);
    return found;
}

void freeaddrinfo(struct addrinfo *info)
{
    struct addrinfo *next;

    while (info) {
        next = info->ai_next;
        free(info->ai_canonname);
        free(info);
        info = next;
    }
}

int getaddrinfo(const char *host, const char *service,
    const struct addrinfo *hints, struct addrinfo **results)
{
    int flags = hints ? hints->ai_flags : 0;
    int family = hints ? hints->ai_family : AF_UNSPEC;
    int type = hints ? hints->ai_socktype : 0;
    int protocol = hints ? hints->ai_protocol : 0;
    int allowed = SERVICE_TCP | SERVICE_UDP;
    unsigned short ports[2];
    struct sockaddr_in address;
    struct lookup_result *node;
    struct addrinfo **tail;
    const char *canonical = host;
    char host_name[RECORD_BYTES];
    int index, status;

    *results = NULL;
    if (!host && !service)
        return EAI_NONAME;
    if (flags & ~(AI_PASSIVE | AI_CANONNAME | AI_NUMERICHOST | AI_NUMERICSERV))
        return EAI_BADFLAGS;
    if (family != AF_INET && family != AF_UNSPEC)
        return EAI_FAMILY;
    if (type == SOCK_STREAM)
        allowed = SERVICE_TCP;
    else if (type == SOCK_DGRAM)
        allowed = SERVICE_UDP;
    else if (type)
        return EAI_SOCKTYPE;
    if (protocol == IPPROTO_TCP)
        allowed &= SERVICE_TCP;
    else if (protocol == IPPROTO_UDP)
        allowed &= SERVICE_UDP;
    else if (protocol)
        return EAI_SOCKTYPE;
    if (!allowed)
        return EAI_SOCKTYPE;
    allowed = service_ports(service, allowed, flags, ports);
    if (!allowed)
        return EAI_SERVICE;

    memset(&address, 0, sizeof(address));
    address.sin_len = sizeof(address);
    address.sin_family = AF_INET;
    if (!host) {
        if (!(flags & AI_PASSIVE))
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    } else if (inet_pton(AF_INET, host, &address.sin_addr) != 1) {
        if ((flags & AI_NUMERICHOST) || !*host)
            return EAI_NONAME;
        if (hosts_address(host, &address.sin_addr, host_name)) {
            canonical = host_name;
        } else if (!strcasecmp(host, "localhost")) {
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            canonical = "localhost";
        } else {
            status = resolve(host, &address.sin_addr);
            if (status == -3 || status == -4)
                return EAI_AGAIN;
            if (status)
                return EAI_NONAME;
        }
    }

    tail = results;
    for (index = 0; index < 2; ++index) {
        if (!(allowed & (1 << index)))
            continue;
        node = calloc(1, sizeof(*node));
        if (!node)
            goto failed;
        *tail = &node->info;
        node->info.ai_family = AF_INET;
        node->info.ai_socktype = index == 0 ? SOCK_STREAM : SOCK_DGRAM;
        node->info.ai_protocol = index == 0 ? IPPROTO_TCP : IPPROTO_UDP;
        node->info.ai_addrlen = sizeof(node->address);
        node->info.ai_addr = (struct sockaddr *)&node->address;
        node->address = address;
        node->address.sin_port = ports[index];
        if (canonical && (flags & AI_CANONNAME) && tail == results) {
            node->info.ai_canonname = strdup(canonical);
            if (!node->info.ai_canonname)
                goto failed;
        }
        tail = &node->info.ai_next;
    }
    return 0;

failed:
    freeaddrinfo(*results);
    *results = NULL;
    return EAI_MEMORY;
}

const char *gai_strerror(int error)
{
    switch (error) {
    case 0: return "Success";
    case EAI_AGAIN: return "Temporary failure in name resolution";
    case EAI_BADFLAGS: return "Invalid address flags";
    case EAI_FAIL: return "Name resolution failed";
    case EAI_FAMILY: return "Unsupported address family";
    case EAI_MEMORY: return "Out of memory";
    case EAI_NONAME: return "Name or address unknown";
    case EAI_SERVICE: return "Service unavailable for socket type";
    case EAI_SOCKTYPE: return "Unsupported socket type or protocol";
    case EAI_SYSTEM: return "System error";
    default: return "Unknown address error";
    }
}
