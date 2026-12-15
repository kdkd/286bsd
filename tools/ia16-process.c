#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t pipe_children[NATIVE_FD_COUNT];

static void run_shell(const char *command)
{
    execl("/bin/sh", "sh", "-c", command, (char *)NULL);
    _exit(127);
}

static int wait_for_shell(pid_t child)
{
    int status;

    if (waitpid(child, &status, 0) == child) return status;
    errno = ECHILD;
    return -1;
}

int system(const char *command)
{
    int status;
    pid_t child = fork();

    if (child < 0) {
        errno = EAGAIN;
        return command ? -1 : 0;
    }
    if (!child) run_shell(command ? command : "exit 0");
    status = wait_for_shell(child);
    return command ? status : status == 0;
}

FILE *popen(const char *command, const char *mode)
{
    int ends[2], writing, parent, child, target, fd;
    pid_t pid;
    FILE *stream;

    if (!command || !mode || (mode[0] != 'r' && mode[0] != 'w') || mode[1]) {
        errno = EINVAL;
        return NULL;
    }
    if (pipe(ends) < 0) {
        errno = EMFILE;
        return NULL;
    }
    writing = mode[0] == 'w';
    parent = ends[writing];
    child = ends[!writing];
    if (pipe_children[parent] || pipe_children[child] || !(stream = fdopen(parent, mode))) {
        close(parent);
        close(child);
        errno = EIO;
        return NULL;
    }

    pid = fork();
    if (pid < 0) {
        fclose(stream);
        close(child);
        errno = EAGAIN;
        return NULL;
    }
    if (!pid) {
        for (fd = 0; fd < NATIVE_FD_COUNT; ++fd)
            if (pipe_children[fd]) close(fd);
        close(parent);
        target = writing ? STDIN_FILENO : STDOUT_FILENO;
        if (dup2(child, target) < 0) _exit(127);
        close(child);
        run_shell(command);
    }
    close(child);
    pipe_children[parent] = pid;
    return stream;
}

int pclose(FILE *stream)
{
    int fd = fileno(stream), closed, status;
    pid_t child;

    if (fd < 0 || fd >= NATIVE_FD_COUNT || !pipe_children[fd]) {
        errno = ECHILD;
        return -1;
    }
    child = pipe_children[fd];
    pipe_children[fd] = 0;
    closed = fclose(stream);
    status = wait_for_shell(child);
    if (status >= 0 && closed < 0) {
        errno = EIO;
        return -1;
    }
    return status;
}
