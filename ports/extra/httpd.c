#include <ctype.h>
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

int deadline, listener;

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

int line(int fd, char *buf, int size, int *remaining, int allowLF)
{
    char octet[1];
    int used, last = 0;

    for (used = 0; used < size; used++) {
        if (!*remaining || !ready(fd, POLLIN) || read(fd, octet, 1) != 1) return -1;
        *remaining = *remaining - 1;
        if (octet[0] == 10) {
            if (last == 13) used--;
            else if (!allowLF) return -1;
            if (buf) buf[used] = 0;
            return used;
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

int sendtext(int fd, char *text)
{
    return sendall(fd, text, strlen(text));
}

char *mime_header(void)
{
    return "\r\nContent-Type: ";
}

int reply(int fd, char *status, char *type)
{
    if (sendtext(fd, "HTTP/1.0 ") || sendtext(fd, status)) return -1;
    if (type && (sendtext(fd, mime_header()) || sendtext(fd, type))) return -1;
    return sendtext(fd, "\r\nConnection: close\r\n\r\n");
}

int html_text(int client, char *buf, int size)
{
    int i, start = 0;
    char *escape;

    for (i = 0; i < size; i++) {
        if (buf[i] == '&') escape = "&amp;";
        else if (buf[i] == '<') escape = "&lt;";
        else if (buf[i] == '>') escape = "&gt;";
        else continue;
        if (sendall(client, buf + start, i - start) || sendtext(client, escape)) return -1;
        start = i + 1;
    }
    return sendall(client, buf + start, size - start);
}

int body(int client, int source, int head, int html)
{
    char buf[128];
    int n;

#ifndef GUEST_CGI
    if (!head && html && sendtext(client, "<!doctype html><meta charset=utf-8><title>286BSD</title>"
                                 "<h1>286BSD system status</h1><a href=/cgi-bin/status>Text</a><pre>")) return -1;
#endif
    while (ready(source, POLLIN)) {
        n = read(source, buf, sizeof(buf));
        if (n < 0) return n;
        if (!n) return !head && html ? sendtext(client, "</pre>\n") : 0;
        if (!head && (html ? html_text(client, buf, n) : sendall(client, buf, n))) return -1;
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
#ifdef GUEST_CGI
    if (!strcmp(&path[strlen(path)-3], ".m4")) {
        execl("/usr/local/bin/m4", "m4", path, 0);
        execl("/spool/bin/m4", "m4", path, 0);
        exit(1);
    }
#endif
    execl(path, path, "-g", method, query, 0);
    exit(1);
}

void cgi(int client, char *path, char *method, char *query)
{
    char header[64];
    char *type;
    int channel[2];
    int limit[1];
    int pid, result, html;

    if (pipe(channel)) pid = -1;
    else {
        pid = fork();
        if (!pid) child(client, channel, path, method, query);
        close(channel[1]);
        if (pid < 0) close(channel[0]);
    }
    if (pid < 0) {
        reply(client, "503 Service Unavailable", 0);
        return;
    }
    limit[0] = 128;
    result = line(channel[0], header, sizeof(header), limit, 1);
    type = &header[14];
    if (result > 14 && !strncmp(header, mime_header() + 2, 14) &&
        (!strcmp(type, "text/plain") || !strcmp(type, "text/html") ||
         !strcmp(type, "application/json")) &&
        line(channel[0], &header[result + 1], 2, limit, 1) == 0) {
#ifdef GUEST_CGI
        html = 0;
#else
        html = !strcmp(type, "text/plain") && !strcmp(query, "format=html");
#endif
        if (!reply(client, "200 OK", html ? "text/html" : type))
            body(client, channel[0], method[0] == 'H', html);
    } else reply(client, "502 Bad Gateway", 0);
    close(channel[0]);
    waitpid(pid, 0, WNOHANG);
}

#ifdef GUEST_CGI
int guest_path(char *uri, char *program)
{
    char *name = uri + 16;
    char *scan = name;
    int ch, fd;

    if (strncmp(uri, "/~guest/cgi-bin/", 16) || !*name || *name == '.' || strlen(name) > 31) return 1;
    while ((ch = *scan++))
        if (!isalnum(ch) && !strchr("._-", ch)) return 1;
    strcpy(program, "/home/guest/public_html/cgi-bin/");
    strcat(program, name);
    fd = open(program, O_RDONLY);
    if (fd < 0) return 1;
    close(fd);
    return 0;
}

#endif

void request(int client, char *script)
{
    char first[96];
#ifdef GUEST_CGI
    char program[64];
#endif
    char *path, *version, *query;
    int limit[1];
    int n;

    deadline = second() + 8;
    limit[0] = 1024;
    if (line(client, first, sizeof(first), limit, 0) < 0) return;
    for (;;) {
        n = line(client, 0, 1024, limit, 0);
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
#ifdef GUEST_CGI
    if (guest_path(path, program)) path = 0;
    script = program;
#else
    if (strcmp(path, "/cgi-bin/status")) path = 0;
#endif
    if (!path || strlen(query) > 48) {
        reply(client, "404 Not Found", 0);
        return;
    }
    cgi(client, script, first, query);
}

int main(int argc, char **argv)
{
    char addr[16] = {16, AF_INET};
    int client, port;

#ifdef GUEST_CGI
    if (argc != 2 || getuid() != 1000) {
        fputs("usage: guesthttpd PORT as guest\n", stderr);
        return 2;
    }
#else
    if (argc != 3 || strlen(argv[2]) > 63 ||
        (strncmp(argv[2], "/root/", 6) && strncmp(argv[2], "/mnt/dos/", 9)) || strstr(argv[2], "..")) {
        fputs("usage: httpd PORT /root/PROGRAM\n", stderr);
        return 2;
    }
#endif
    port = atoi(argv[1]);
    if (port < 1) return 2;
    addr[2] = port >> 8;
    addr[3] = port;
    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener < 0 || bind(listener, addr, 16) || listen(listener, 1)) {
        fputs("httpd: cannot listen\n", stderr);
        return 1;
    }
    for (;;) {
        client = accept(listener, 0, 0);
        if (client < 0) return 1;
        waitpid(-1, 0, WNOHANG);
        request(client, argv[2]);
        close(client);
    }
}
