#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syslimits.h>
#include <sys/wait.h>
#include <unistd.h>

static int run(char **arguments, int output)
{
    int status;
    pid_t child = fork();

    if (child < 0) {
        perror("fork");
        return 1;
    }
    if (child == 0) {
        if (output >= 0 && output != STDOUT_FILENO) {
            if (dup2(output, STDOUT_FILENO) < 0) {
                perror("dup2");
                _exit(1);
            }
            close(output);
        }
        execv(arguments[0], arguments);
        perror(arguments[0]);
        _exit(127);
    }
    if (waitpid(child, &status, 0) != child) {
        perror("waitpid");
        return 1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

static const char *basename_of(const char *path)
{
    const char *leaf = strrchr(path, '/');
    return leaf ? leaf + 1 : path;
}

static int compile(const char *source, const char *output, int mode,
    char **subc, int last)
{
    static const char header[] = "%include \"/usr/src/ports/subc/subc-286.inc\"\n";
    static const char footer[] = "\nsubc_program_end:\n";
    static const char object[] = "; 286BSD SubC object 1\n";
    static const char temp_output[] = ".cc-out.XXXXXX";
    static const char temp_assembly[] = ".cc-asm.XXXXXX";
    const char *slash;
    char default_output[PATH_MAX], assembly[96], target[96];
    char source_path[PATH_MAX], output_path[PATH_MAX];
    char *assembler[8];
    int fd = -1, result = 1, has_target = 0, has_assembly = 0;
    size_t length;

    subc[last++] = mode == 'E' ? "-E" : "-c";
    if (mode != 'E') subc[last++] = mode == 'c' ? "999" : "1";
    if (*source == '-') subc[last++] = "--";
    subc[last++] = (char *)source;
    subc[last] = NULL;
    if (mode == 'E' && !output) {
        execv(subc[0], subc);
        perror(subc[0]);
        return 1;
    }
    if (!output) {
        output = "a.out";
        if (mode == 'c' || mode == 'S') {
            const char *leaf = basename_of(source);
            length = strlen(leaf);
            if (length >= sizeof(default_output)) goto invalid_output;
            memcpy(default_output, leaf, length + 1);
            default_output[length - 1] = mode == 'c' ? 'o' : 's';
            output = default_output;
        }
    }
    if (!*output || !strcmp(source, output) ||
        (realpath(source, source_path) && realpath(output, output_path) &&
         !strcmp(source_path, output_path)))
        goto invalid_output;
    slash = strrchr(output, '/');
    length = slash ? (size_t)(slash - output) + 1 : 0;
    if (length + sizeof(temp_output) > sizeof(target)) goto invalid_output;

    memcpy(target, output, length);
    memcpy(target + length, temp_output, sizeof(temp_output));
    fd = mkstemp(target);
    if (fd < 0) goto failure;
    has_target = 1;
    if (!mode) {
        if (close(fd) < 0) goto failure;
        memcpy(assembly, output, length);
        memcpy(assembly + length, temp_assembly, sizeof(temp_assembly));
        fd = mkstemp(assembly);
        if (fd < 0) goto failure;
        has_assembly = 1;
    }
    if (mode == 'c' && write(fd, object, sizeof(object) - 1) != sizeof(object) - 1)
        goto failure;
    if (!mode || mode == 'S') {
        if (write(fd, header, sizeof(header) - 1) != sizeof(header) - 1)
            goto failure;
    }
    result = run(subc, fd);
    if (result) goto cleanup;
    if (!mode || mode == 'S') {
        if (write(fd, footer, sizeof(footer) - 1) != sizeof(footer) - 1)
            goto failure;
    }
    if (close(fd) < 0) goto failure;
    fd = -1;
    if (!mode) {
        assembler[0] = "/usr/bin/mininasm";
        assembler[1] = "-O999";
        assembler[2] = "-f";
        assembler[3] = "bin";
        assembler[4] = "-o";
        assembler[5] = target;
        assembler[6] = assembly;
        assembler[7] = NULL;
        result = run(assembler, -1);
        if (!result && chmod(target, 0755) < 0) goto failure;
    }
    if (!result) {
        if (rename(target, output) < 0) goto failure;
        has_target = 0;
    }
    goto cleanup;

invalid_output:
    fprintf(stderr, "cc: invalid output path for %s\n", source);
    return 2;
failure:
    perror("cc");
    result = 1;
cleanup:
    if (fd >= 0) close(fd);
    if (has_target) unlink(target);
    if (has_assembly) unlink(assembly);
    return result;
}

int main(int argc, char **argv)
{
    const char *output = NULL, *leaf, *value;
    char **sources = argv + 1;
    char definitions[160], *subc[17], *argument;
    int index, option, operands_only = 0, count = 0;
    int last = 1, mode = 0, is_cpp, result = 0, status;
    size_t length, used = 0;

    subc[0] = "/usr/bin/subc";
    leaf = basename_of(argv[0]);
    is_cpp = !strcmp(leaf, "cpp");
    if (is_cpp) mode = 'E';
    if (argc == 2 && !strcmp(argv[1], "--version")) {
        puts("cc (286BSD SubC and mininasm)");
        return 0;
    }
    for (index = 1; index < argc; index++) {
        argument = argv[index];
        if (operands_only || argument[0] != '-' || !argument[1]) {
            /* Pack operands into argv slots that have already been parsed. */
            sources[count++] = argument;
            continue;
        }
        if (!strcmp(argument, "--")) {
            operands_only = 1;
            continue;
        }
        for (argument++; *argument; argument++) {
            option = *argument;
            if (option == 'c' || option == 'E' || option == 'S') {
                if (mode && mode != option) goto usage;
                mode = option;
                continue;
            }
            if (option != 'o' && option != 'D' && option != 'U' && option != 'I')
                goto usage;
            value = argument + 1;
            if (!*value) {
                if (++index == argc) goto usage;
                value = argv[index];
            }
            if (option == 'o') {
                if (output) goto usage;
                output = value;
                break;
            }
            length = strlen(value);
            if (!length || last >= 12 || length + 3 > sizeof(definitions) - used)
                goto usage;
            subc[last++] = definitions + used;
            definitions[used++] = '-';
            definitions[used++] = (char)option;
            memcpy(definitions + used, value, length + 1);
            used += length + 1;
            break;
        }
    }
    if (!count && is_cpp) return compile("-", output, mode, subc, last);
    if (!count || (count > 1 && (output || (mode != 'c' && mode != 'S'))))
        goto usage;
    if (mode != 'E') {
        for (index = 0; index < count; index++) {
            leaf = basename_of(sources[index]);
            length = strlen(leaf);
            if (length < 3 || strcmp(leaf + length - 2, ".c")) goto usage;
        }
    }
    for (index = 0; index < count; index++) {
        status = compile(sources[index], output, mode, subc, last);
        if (status >= 128) return status;
        if (status && !result) result = status;
    }
    return result;

usage:
    if (is_cpp)
        fprintf(stderr, "usage: cpp [-o output] [-D name] [-U name] [-I dir] [file]\n");
    else
        fprintf(stderr, "usage: cc [-c|-E|-S] [-o output] [-D name] [-U name] [-I dir] file.c [file.c ...]\n");
    return 2;
}
