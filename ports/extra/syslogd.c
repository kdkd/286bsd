#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define LOG_TEXT_BYTES 72
#define PATH_BYTES 64
#define ARCHIVE_LIMIT 16384

static int archive_fd = -1;
static char backup[PATH_BYTES];

static int open_log(char *path)
{
    return open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
}

static int archive_log(char *path, char *line, int length)
{
    int info[3];

    if (fstat(archive_fd, info)) return 1;
    if (info[2] || info[1] < 0 || info[1] > ARCHIVE_LIMIT - length - 1) {
        close(archive_fd);
        archive_fd = -1;
        if (rename(path, backup)) return 1;
        archive_fd = open_log(path);
        if (archive_fd < 0) return 1;
    }
    line[length] = '\n';
    length++;
    return write(archive_fd, line, length) != length;
}

int main(int argc, char **argv)
{
    unsigned char packet[LOG_TEXT_BYTES];
    unsigned char peer[16];
    char line[LOG_TEXT_BYTES + 1], *archive = 0;
    int length[1];
    int fd, n, i, at, value;

    if (argc == 3 && !strcmp(argv[1], "-o")) {
        archive = argv[2];
        n = strlen(archive);
        if (!n || n > PATH_BYTES - 3 || archive[n - 1] == '/') return 2;
        memcpy(backup, archive, n);
        memcpy(backup + n, ".0", 3);
    } else if (argc != 1) {
        puts("usage: syslogd [-o LOGFILE]");
        return 2;
    }
    fd=socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    memset(peer, 0, 16);
    peer[0]=16;
    peer[1]=AF_INET;
    peer[2]=2;
    peer[3]=2;
    if (fd<0 || bind(fd, peer, 16)) {
        puts("syslogd: cannot bind UDP port 514");
        return 1;
    }
    if (archive) {
        archive_fd = open_log(archive);
        if (archive_fd < 0) {
            puts("syslogd: cannot open log file");
            return 1;
        }
    }

    while (1) {
        length[0]=16;
        n=recvfrom(fd, packet, sizeof(packet), 0, peer, length);
        if (n<0) {
            puts("syslogd: receive failed");
            return 1;
        }
        if (n) {
            at=0;
            for (i=4; i<8; i++) {
                value=peer[i];
                if (value>=100) {
                    line[at]='0'+value/100;
                    at++;
                }
                if (value>=10) {
                    line[at]='0'+value/10%10;
                    at++;
                }
                line[at]='0'+value%10;
                at++;
                if (i==7) line[at]=' ';
                else line[at]='.';
                at++;
            }
            for (i=0; i<n && at<LOG_TEXT_BYTES; i++) {
                value=packet[i];
                if (value<32 || value>126) value='?';
                line[at]=value;
                at++;
            }
            line[at]=0;
            if (logwrite(line)) {
                puts("syslogd: log write failed");
                return 1;
            }
            if (archive_fd >= 0 && archive_log(archive, line, at)) {
                if (archive_fd >= 0) close(archive_fd);
                archive_fd = -1;
                logwrite("syslogd: disk log disabled after a write error");
            }
        }
    }
}
