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

static int parse_number(const char *text, unsigned int limit, unsigned short *number)
{
    unsigned int value = 0;
    unsigned int digit;

    if (!*text)
        return 0;
    do {
        digit = (unsigned int)(*text++ - '0');
        if (digit > 9 || value > (limit - digit) / 10)
            return 0;
        value = 10 * value + digit;
    } while (*text);
    *number = value;
    return 1;
}

static int parse_port(const char *text, unsigned short *port)
{
    if (!parse_number(text, 65535U, port))
        return 0;
    *port = htons(*port);
    return 1;
}

static char *read_service(FILE *file, char *line, char **aliases,
    char **protocol, unsigned short *port)
{
    char *service, *entry, *slash;

    while (read_record(file, line)) {
        *aliases = line;
        service = field(aliases);
        entry = field(aliases);
        if (!service || !entry)
            continue;
        slash = strchr(entry, '/');
        if (!slash || !slash[1])
            continue;
        *slash = 0;
        *protocol = slash + 1;
        if (parse_port(entry, port))
            return service;
    }
    return NULL;
}

static int service_ports(const char *name, int allowed, int flags,
    unsigned short *ports)
{
    FILE *file;
    char line[RECORD_BYTES];
    char *rest, *alias, *protocol;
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
    while (found != allowed && (alias = read_service(file, line, &rest,
        &protocol, &port)) != NULL) {
        if (!strcmp(protocol, "tcp"))
            type = SERVICE_TCP;
        else if (!strcmp(protocol, "udp"))
            type = SERVICE_UDP;
        else
            continue;
        if (!(type & allowed) || (type & found))
            continue;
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

static struct servent *find_service(const char *name, unsigned short port,
    const char *protocol)
{
    /* A single-byte alias and its separator need two record bytes. */
    static char saved_line[RECORD_BYTES];
    static char *saved_aliases[RECORD_BYTES / 2];
    static struct servent result;
    FILE *file;
    char line[RECORD_BYTES] = { 0 };
    char *aliases[RECORD_BYTES / 2];
    char *service, *rest, *proto, *alias;
    unsigned short entry;
    int count, found, index;

    file = fopen("/etc/services", "r");
    if (!file)
        return NULL;
    while ((service = read_service(file, line, &rest, &proto, &entry)) != NULL) {
        if ((protocol && strcmp(proto, protocol)) || (!name && entry != port))
            continue;
        found = !name || !strcmp(service, name);
        count = 0;
        while ((alias = field(&rest)) != NULL) {
            aliases[count++] = alias;
            if (!found && !strcmp(alias, name))
                found = 1;
        }
        if (found)
            break;
    }
    fclose(file);
    if (!service)
        return NULL;
    memcpy(saved_line, line, sizeof(saved_line));
    for (index = 0; index < count; ++index)
        saved_aliases[index] = saved_line + (aliases[index] - line);
    saved_aliases[count] = NULL;
    result.s_name = saved_line + (service - line);
    result.s_aliases = saved_aliases;
    result.s_port = (int)entry;
    result.s_proto = saved_line + (proto - line);
    return &result;
}

struct servent *getservbyname(const char *name, const char *protocol)
{
    return name && *name ? find_service(name, 0, protocol) : NULL;
}

struct servent *getservbyport(int port, const char *protocol)
{
    return find_service(NULL, (unsigned short)port, protocol);
}

static FILE *protocol_file;
static int protocol_stayopen;

void setprotoent(int stayopen)
{
    if (protocol_file) {
        fseek(protocol_file, 0L, SEEK_SET);
        clearerr(protocol_file);
    } else {
        protocol_file = fopen("/etc/protocols", "r");
    }
    protocol_stayopen |= stayopen != 0;
}

void endprotoent(void)
{
    if (protocol_file) {
        fclose(protocol_file);
        protocol_file = NULL;
    }
    protocol_stayopen = 0;
}

struct protoent *getprotoent(void)
{
    static struct {
        struct protoent entry;
        char line[RECORD_BYTES];
        char *aliases[RECORD_BYTES / 2];
    } *result;
    char *rest, *name, *entry, *alias;
    char **next;
    unsigned short number;

    if (!protocol_file)
        protocol_file = fopen("/etc/protocols", "r");
    if (!protocol_file)
        return NULL;
    if (!result) {
        result = malloc(sizeof(*result));
        if (!result)
            return NULL;
    }
    while (read_record(protocol_file, result->line)) {
        rest = result->line;
        name = field(&rest);
        entry = field(&rest);
        if (!name || !entry || !parse_number(entry, 255, &number))
            continue;
        next = result->aliases;
        while ((alias = field(&rest)) != NULL)
            *next++ = alias;
        *next = NULL;
        result->entry.p_name = name;
        result->entry.p_aliases = result->aliases;
        result->entry.p_proto = number;
        return &result->entry;
    }
    return NULL;
}

static struct protoent *find_protocol(const char *name, int number)
{
    struct protoent *result;
    char **alias;

    setprotoent(0);
    while ((result = getprotoent()) != NULL) {
        if (!name) {
            if (result->p_proto == number)
                break;
            continue;
        }
        if (!strcmp(result->p_name, name))
            break;
        alias = result->p_aliases;
        while (*alias && strcmp(*alias, name))
            ++alias;
        if (*alias)
            break;
    }
    if (!protocol_stayopen)
        endprotoent();
    return result;
}

struct protoent *getprotobyname(const char *name)
{
    return name && *name ? find_protocol(name, 0) : NULL;
}

struct protoent *getprotobynumber(int number)
{
    return number >= 0 && number <= 255 ? find_protocol(NULL, number) : NULL;
}

static int lookup_hosts(const char *name, struct in_addr *address,
    char *canonical, char **aliases)
{
    FILE *file = fopen("/etc/hosts", "r");
    char line[RECORD_BYTES];
    char *rest, *number, *first, *alias, *end;
    struct in_addr entry;
    int count, index, found = 0;

    if (!file)
        return 0;
    while (read_record(file, line)) {
        end = line + strlen(line) + 1;
        rest = line;
        number = field(&rest);
        first = field(&rest);
        if (!first || inet_pton(AF_INET, number, &entry) != 1)
            continue;
        if (!name && address->s_addr != entry.s_addr)
            continue;
        found = !name || !strcasecmp(first, name);
        count = 0;
        while ((!found || aliases) && (alias = field(&rest)) != NULL) {
            if (aliases)
                aliases[count++] = alias;
            if (name && !strcasecmp(alias, name))
                found = 1;
        }
        if (!found)
            continue;

        *address = entry;
        if (aliases) {
            memcpy(canonical, first, end - first);
            for (index = 0; index < count; ++index)
                aliases[index] = canonical + (aliases[index] - first);
            aliases[count] = NULL;
        } else {
            strcpy(canonical, first);
        }
        break;
    }
    fclose(file);
    if (aliases && !found)
        aliases[0] = NULL;
    return found;
}

int h_errno;

static char host_entry_name[RECORD_BYTES];
static char *host_aliases[RECORD_BYTES / 2];
static struct in_addr host_address;
static char *host_addresses[] = {(char *)&host_address, NULL};
static struct hostent host_entry = {
    host_entry_name, host_aliases, AF_INET, sizeof(host_address), host_addresses
};

struct hostent *gethostbyname2(const char *name, int family)
{
    int status;

    if (family != AF_INET) {
        h_errno = NO_RECOVERY;
        return NULL;
    }
    if (!name || !*name) {
        h_errno = HOST_NOT_FOUND;
        return NULL;
    }
    h_errno = 0;
    host_aliases[0] = NULL;
    if (inet_pton(AF_INET, name, &host_address) != 1) {
        if (lookup_hosts(name, &host_address, host_entry_name, host_aliases))
            return &host_entry;
        if (!strcasecmp(name, "localhost")) {
            host_address.s_addr = htonl(INADDR_LOOPBACK);
            name = "localhost";
        } else {
            status = resolve(name, &host_address);
            if (status) {
                h_errno = status == -3 || status == -4 ?
                    TRY_AGAIN : HOST_NOT_FOUND;
                return NULL;
            }
        }
    }
    /* Numeric literals and names accepted by the DNS worker fit here. */
    memmove(host_entry_name, name, strlen(name) + 1);
    return &host_entry;
}

struct hostent *gethostbyname(const char *name)
{
    return gethostbyname2(name, AF_INET);
}

struct hostent *gethostbyaddr(const void *address, socklen_t length, int family)
{
    struct in_addr entry;

    if (!address || family != AF_INET || length != sizeof(entry)) {
        h_errno = NO_RECOVERY;
        return NULL;
    }
    memcpy(&entry, address, sizeof(entry));
    host_address = entry;
    if (!lookup_hosts(NULL, &host_address, host_entry_name, host_aliases)) {
        h_errno = HOST_NOT_FOUND;
        return NULL;
    }
    h_errno = 0;
    return &host_entry;
}

const char *hstrerror(int error)
{
    switch (error) {
    case 0: return "Success";
    case HOST_NOT_FOUND: return "Host not found";
    case TRY_AGAIN: return "Temporary failure in name resolution";
    case NO_RECOVERY: return "Name resolution failed";
    case NO_DATA: return "No address for host";
    default: return "Unknown host error";
    }
}

void herror(const char *prefix)
{
    if (prefix && *prefix) {
        fputs(prefix, stderr);
        fputs(": ", stderr);
    }
    fputs(hstrerror(h_errno), stderr);
    fputc('\n', stderr);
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
        if (lookup_hosts(host, &address.sin_addr, host_name, NULL)) {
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

static void format_service(unsigned short port, int flags, char *name)
{
    const char *wanted = flags & NI_DGRAM ? "udp" : "tcp";
    FILE *file;
    char line[RECORD_BYTES];
    char *service, *aliases, *protocol;
    unsigned short entry;

    if (!(flags & NI_NUMERICSERV) && (file = fopen("/etc/services", "r"))) {
        while ((service = read_service(file, line, &aliases, &protocol,
            &entry)) != NULL) {
            if (entry == port && !strcmp(protocol, wanted)) {
                strcpy(name, service);
                break;
            }
        }
        fclose(file);
        if (service)
            return;
    }
    snprintf(name, RECORD_BYTES, "%u", (unsigned int)ntohs(port));
}

int getnameinfo(const struct sockaddr *sa, socklen_t salen, char *host,
    size_t hostlen, char *serv, size_t servlen, int flags)
{
    struct sockaddr_in address;
    char hostname[RECORD_BYTES], service[RECORD_BYTES];
    size_t hostbytes = 0, servbytes = 0;

    if (flags & ~(NI_NOFQDN | NI_NUMERICHOST | NI_NAMEREQD |
        NI_NUMERICSERV | NI_DGRAM))
        return EAI_BADFLAGS;
    if (!sa || salen != (socklen_t)sizeof(address) || sa->sa_family != AF_INET)
        return EAI_FAMILY;
    if ((!host || !hostlen) && (!serv || !servlen))
        return EAI_NONAME;
    memcpy(&address, sa, sizeof(address));
    if (host && hostlen) {
        if ((flags & NI_NUMERICHOST) ||
            !lookup_hosts(NULL, &address.sin_addr, hostname, NULL)) {
            if (flags & NI_NAMEREQD)
                return EAI_NONAME;
            if (!inet_ntop(AF_INET, &address.sin_addr, hostname, sizeof(hostname)))
                return EAI_SYSTEM;
        }
        hostbytes = strlen(hostname) + 1;
        if (hostbytes > hostlen)
            return EAI_OVERFLOW;
    }
    if (serv && servlen) {
        format_service(address.sin_port, flags, service);
        servbytes = strlen(service) + 1;
        if (servbytes > servlen)
            return EAI_OVERFLOW;
    }
    if (hostbytes)
        memcpy(host, hostname, hostbytes);
    if (servbytes)
        memcpy(serv, service, servbytes);
    return 0;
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
    case EAI_OVERFLOW: return "Output buffer too small";
    default: return "Unknown address error";
    }
}
