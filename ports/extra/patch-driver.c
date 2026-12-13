#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_BYTES 64

static int open_temp(char *temp, char *path)
{
    char *hex = "0123456789abcdef";
    char *slash = strrchr(path, '/');
    int i, prefix = slash ? slash - path + 1 : 0;
    int pid = getpid(), fd;

    if (!path[prefix] || prefix + 7 >= PATH_BYTES) return -1;
    memcpy(temp, path, prefix);
    memcpy(temp + prefix, ".p00000", 8);
    for (i = 0; i < 4; i++) {
        temp[prefix + 2 + i] = hex[pid & 15];
        pid = pid >> 4;
    }
    for (i = 0; i < 16; i++) {
        temp[prefix + 6] = hex[i];
        if (strcmp(temp + prefix, path + prefix)) {
            fd = open(temp, O_WRONLY | O_CREAT | O_EXCL, 0644);
            if (fd >= 0) return fd;
        }
    }
    return -1;
}

static int failure(void)
{
    char *message = "patch: cannot write named output\r\n";

    write(2, message, strlen(message));
    return 1;
}

int main(int argc, char **argv)
{
    char temp[PATH_BYTES], *target = 0;
    int fd = 1, arg = 1, pid = 0, status[1], info[3], executable, closed;

    if (argc > 1 && !strcmp(argv[1], "-o")) {
        if (argc > 2) target = argv[2];
        arg = 3;
    }
    if (argc - arg < 1 || argc - arg > 2) {
        char *usage = "usage: patch [-o OUTPUT] OLD [DELTA]\r\n";

        write(2, usage, strlen(usage));
        return 2;
    }
    if (target && strcmp(target, "-")) {
        executable = !stat(argv[arg], info) && (info[0] & 0111);
        fd = open_temp(temp, target);
        if (fd < 0) return failure();
        pid = fork();
    }
    if (!pid) {
        if (fd != 1) {
            if (dup2(fd, 1) != 1) return failure();
            close(fd);
        }
        /* Forward the operands with argv[0] in front of them. */
        execv("/spool/bin/patch-apply", argv + (arg - 1));
        execv("/usr/local/bin/patch-apply", argv + (arg - 1));
        write(2, "patch: patch-apply unavailable\r\n", 32);
        return 1;
    }
    closed = close(fd);
    if (pid > 0 && waitpid(pid, status, 0) == pid && !status[0] && !closed) {
        if ((!executable || !chmod(temp, 0755)) && !rename(temp, target)) return 0;
        failure();
    } else if (pid < 0 || closed) failure();
    unlink(temp);
    return 1;
}
