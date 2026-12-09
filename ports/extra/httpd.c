#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

/* Requests and CGI headers share the same bounded line reader. */
int deadline;
int listener;

int second(void)
{
    int stamp[4];

    if (gettimeofday(stamp, 0)) return deadline;
    return stamp[0];
}

int ready(int fd, int events)
{
    int p[3];

    if (second() - deadline >= 0) return 0;
    p[0] = fd;
    p[1] = events;
    if (poll(p, 1, 3000) != 1) return 0;
    return p[2] & (events | POLLHUP);
}

/* Consume one line and charge its wire length against the header budget. */
int line(int fd, char *buf, int size, int *remaining)
{
    char octet[1];
    int used, last = 0;

    for (used = 0; used < size; used++) {
        if (!*remaining || !ready(fd, POLLIN) || read(fd, octet, 1) != 1) return -1;
        *remaining = *remaining - 1;
        if (octet[0] == 10) {
            if (last != 13) return -1;
            if (buf) buf[used - 1] = 0;
            return used - 1;
        }
        if (last == 13) return -1;
        last = octet[0];
        if (last != 13 && last != 9 && (last < 32 || last > 126)) return -1;
        if (buf) buf[used] = last;
    }
    return -1;
}

int sendall(int fd, char *buf, int size)
{
    int n, sent = 0;

    while (sent < size) {
        if (!ready(fd, POLLOUT)) return -1;
        n = write(fd, &buf[sent], size - sent);
        if (n < 1) return -1;
        sent = sent + n;
    }
    return 0;
}

int reply(int fd, char *status, char *type)
{
    if (sendall(fd, "HTTP/1.0 ", 9) || sendall(fd, status, strlen(status))) return -1;
    if (type && (sendall(fd, "\r\nContent-Type: ", 16) || sendall(fd, type, strlen(type)))) return -1;
    return sendall(fd, "\r\nConnection: close\r\n\r\n", 23);
}

int body(int client, int source, int head)
{
    char buf[128];
    int n;

    while (ready(source, POLLIN)) {
        n = read(source, buf, sizeof(buf));
        if (n <= 0) return n;
        if (!head && sendall(client, buf, n)) return -1;
    }
    return -1;
}

void child(int client, int *pipefd, char *path, char *method, char *query)
{
    int nullfd;

    close(client);
    close(listener);
    close(pipefd[0]);
    if (dup2(pipefd[1], 1) != 1) exit(1);
    close(pipefd[1]);
    nullfd = open("/dev/null", O_RDWR);
    if (nullfd < 0 || dup2(nullfd, 0) != 0 || dup2(nullfd, 2) != 2) exit(1);
    close(nullfd);
    execl(path, path, "-g", method, query, 0);
    exit(1);
}

void cgi(int client, char *path, char *method, char *query)
{
    char header[64];
    char *type;
    int channel[2];
    int limit[1];
    int pid, result;

    if (pipe(channel)) {
        reply(client, "503 Service Unavailable", 0);
        return;
    }
    pid = fork();
    if (!pid) child(client, channel, path, method, query);
    close(channel[1]);
    if (pid < 0) {
        close(channel[0]);
        reply(client, "503 Service Unavailable", 0);
        return;
    }
    limit[0] = 128;
    result = line(channel[0], header, sizeof(header), limit);
    type = &header[14];
    if (result > 14 && !strncmp(header, "Content-Type: ", 14) &&
        (!strcmp(type, "text/plain") || !strcmp(type, "text/html")) &&
        line(channel[0], &header[result + 1], 2, limit) == 0) {
        if (!reply(client, "200 OK", type)) body(client, channel[0], method[0] == 'H');
    } else reply(client, "502 Bad Gateway", 0);
    close(channel[0]);
    waitpid(pid, 0, WNOHANG);
}

void request(int client, char *script)
{
    char first[96];
    char *path, *version, *query;
    int limit[1];
    int n;

    deadline = second() + 8;
    limit[0] = 1024;
    if (line(client, first, sizeof(first), limit) < 0) return;
    for (;;) {
        n = line(client, 0, 1024, limit);
        if (n < 0) return;
        if (!n) break;
    }
    path = strchr(first, ' ');
    if (!path) return;
    *path = 0;
    path++;
    version = strchr(path, ' ');
    if (!version) return;
    *version = 0;
    version++;
    if (strcmp(version, "HTTP/1.0") && strcmp(version, "HTTP/1.1")) return;
    if (strcmp(first, "GET") && strcmp(first, "HEAD")) {
        reply(client, "501 Not Implemented", 0);
        return;
    }
    query = strchr(path, '?');
    if (query) {
        *query = 0;
        query++;
    } else query = "";
    if (strcmp(path, "/cgi-bin/status") || strlen(query) > 48) {
        reply(client, "404 Not Found", 0);
        return;
    }
    cgi(client, script, first, query);
}

int main(int argc, char **argv)
{
    char addr[16];
    int client, port;

    if (argc != 3 || strlen(argv[2]) > 63 ||
        (strncmp(argv[2], "/root/", 6) && strncmp(argv[2], "/dos/", 5)) || strstr(argv[2], "..")) {
        fputs("usage: httpd PORT /root/PROGRAM\n", stderr);
        return 2;
    }
    port = atoi(argv[1]);
    if (port < 1) return 2;
    memset(addr, 0, 16);
    addr[0] = 16;
    addr[1] = AF_INET;
    addr[2] = port >> 8;
    addr[3] = port;
    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener < 0 || bind(listener, addr, 16) || listen(listener, 1)) {
        fputs("httpd: cannot listen\n", stderr);
        return 1;
    }
    puts("httpd: listening");
    for (;;) {
        client = accept(listener, 0, 0);
        if (client < 0) return 1;
        waitpid(-1, 0, WNOHANG);
        request(client, argv[2]);
        close(client);
    }
}
