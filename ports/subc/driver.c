#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syslimits.h>
#include <sys/wait.h>
#include <unistd.h>

#include "symbols.h"

#define SUBC_RUNTIME "/usr/src/ports/subc/subc-286.inc"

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

static int has_suffix(const char *path, const char *suffix)
{
    size_t length = strlen(path), ending = strlen(suffix);
    return length > ending && !strcmp(path + length - ending, suffix);
}

static const char object[] = "; 286BSD SubC object 1";

static int append_object(const char *path, int module, int fd)
{
    char signature[sizeof(object) + 2], first[32], rest[56];
    char *sed[] = { "/usr/bin/sed", "-e", first, "-e", rest, "--", (char *)path, NULL };
    FILE *input = fopen(path, "r");
    int valid;

    if (!input) {
        perror(path);
        return 1;
    }
    valid = fgets(signature, sizeof(signature), input) != NULL;
    fclose(input);
    if (valid) {
        signature[strcspn(signature, "\r\n")] = 0;
        valid = !strcmp(signature, object);
    }
    if (!valid) {
        fprintf(stderr, "cc: %s is not a combined SubC object\n", path);
        return 1;
    }
    snprintf(first, sizeof(first), "s/^M999\\([_L]\\)/M%d\\1/", module);
    snprintf(rest, sizeof(rest), "s/\\([^A-Za-z0-9_]\\)M999\\([_L]\\)/\\1M%d\\2/g", module);
    return run(sed, fd);
}

static long archive_size(const char *field, size_t width)
{
    unsigned long size = 0;
    size_t i = 0;

    while (i < width && field[i] == ' ') i++;
    if (i == width || field[i] < '0' || field[i] > '9') return -1;
    while (i < width && field[i] >= '0' && field[i] <= '9') {
        size = size * 10 + (field[i++] - '0');
        if (size > 65535UL) return -1;
    }
    while (i < width && field[i] == ' ') i++;
    return i == width ? (long)size : -1;
}

static int copy_member(FILE *input, long size, int fd)
{
    char buffer[512];
    size_t count, written;
    ssize_t sent;

    while (size) {
        count = size > sizeof(buffer) ? sizeof(buffer) : (size_t)size;
        if (fread(buffer, 1, count, input) != count) return 1;
        if (fd >= 0) {
            written = 0;
            while (written < count) {
                sent = write(fd, buffer + written, count - written);
                if (sent <= 0) return 1;
                written += sent;
            }
        }
        size -= count;
    }
    return 0;
}

static int read_symbols(const char *path, struct symbols *symbols)
{
    FILE *input = fopen(path, "r");
    int result;

    if (!input) {
        perror(path);
        return 1;
    }
    result = scan_symbols(input, -1L, symbols, 0);
    fclose(input);
    if (result < 0) fprintf(stderr, "cc: cannot read symbols from %s\n", path);
    return result < 0;
}

static int member_needed(FILE *input, long size, struct symbols *symbols)
{
    char signature[sizeof(object)];

    if (size < (long)sizeof(signature) ||
        fread(signature, 1, sizeof(signature), input) != sizeof(signature) ||
        memcmp(signature, object, sizeof(object) - 1))
        return -1;
    size -= sizeof(signature);
    if (signature[sizeof(signature) - 1] == '\r') {
        if (!size || fgetc(input) != '\n') return -1;
        size--;
    } else if (signature[sizeof(signature) - 1] != '\n') {
        return -1;
    }
    return scan_symbols(input, size, symbols, 1);
}

static int append_archive(const char *path, char *member, const char *assembly,
    int *module, int output)
{
    char header[60], name[64];
    FILE *input = fopen(path, "rb");
    struct symbols symbols = { { NULL } };
    long size, name_size, offset;
    size_t count;
    int fd, pad, metadata, needed, previous, result = 1;

    if (!input) {
        perror(path);
        return 1;
    }
    if (fread(header, 1, 8, input) != 8 || memcmp(header, "!<arch>\n", 8)) {
        fprintf(stderr, "cc: invalid archive %s\n", path);
        goto done;
    }
    if (read_symbols(SUBC_RUNTIME, &symbols) || read_symbols(assembly, &symbols))
        goto done;
    fd = mkstemp(member);
    if (fd < 0) {
        perror(member);
        goto done;
    }
    if (close(fd) < 0) goto invalid_member;
    /* A selected member can refer to an earlier member in this archive. */
    do {
        previous = *module;
        if (fseek(input, 8L, SEEK_SET)) goto invalid_member;
        while ((count = fread(header, 1, sizeof(header), input)) != 0) {
            if (count != sizeof(header) || memcmp(header + 58, "`\n", 2))
                goto invalid_member;
            size = archive_size(header + 48, 10);
            if (size < 0) goto invalid_member;
            pad = size & 1;
            memcpy(name, header, 16);
            name[16] = 0;
            if (!memcmp(name, "#1/", 3)) {
                name_size = archive_size(name + 3, 13);
                if (name_size <= 0 || name_size >= (long)sizeof(name) || name_size > size ||
                    fread(name, 1, (size_t)name_size, input) != (size_t)name_size)
                    goto invalid_member;
                name[name_size] = 0;
                size -= name_size;
            }
            metadata = (name[0] == '/' && (name[1] == ' ' || name[1] == '/')) ||
                !strncmp(name, "/SYM64/", 7) || !strncmp(name, "__.SYMDEF", 9);
            if (metadata) {
                if (copy_member(input, size, -1)) goto invalid_member;
            } else {
                offset = ftell(input);
                if (offset < 0) goto invalid_member;
                needed = member_needed(input, size, &symbols);
                if (needed < 0) goto invalid_member;
                if (!needed) {
                    if (pad && fgetc(input) != '\n') goto invalid_member;
                    continue;
                }
                if (fseek(input, offset, SEEK_SET)) goto invalid_member;
                if (*module >= 999) goto invalid_member;
                fd = open(member, O_WRONLY | O_TRUNC);
                if (fd < 0) goto invalid_member;
                result = copy_member(input, size, fd);
                if (close(fd) < 0 || result) goto invalid_member;
                result = append_object(member, ++*module, output);
                if (result) goto cleanup;
                if (read_symbols(member, &symbols)) {
                    result = 1;
                    goto cleanup;
                }
            }
            if (pad && fgetc(input) != '\n') goto invalid_member;
        }
        if (ferror(input)) goto invalid_member;
    } while (*module != previous);
    result = 0;
    goto cleanup;

invalid_member:
    result = 1;
    fprintf(stderr, "cc: incomplete or invalid archive %s\n", path);
cleanup:
    unlink(member);
done:
    fclose(input);
    free_symbols(&symbols);
    return result;
}

static int translate(const char *source, int mode, int module, int fd,
    char **subc, int last)
{
    char number[8];

    subc[last++] = mode == 'E' ? "-E" : mode == 'M' ? "-M" : "-c";
    if (mode != 'E' && mode != 'M') {
        snprintf(number, sizeof(number), "%d", module);
        subc[last++] = number;
    }
    if (*source == '-') subc[last++] = "--";
    subc[last++] = (char *)source;
    subc[last] = NULL;
    if (mode == 'E' && fd < 0) {
        execv(subc[0], subc);
        perror(subc[0]);
        return 1;
    }
    return run(subc, fd);
}

static int compile(char **sources, int count, const char *output, int mode,
    char **subc, int last)
{
    static const char header[] = "%include \"" SUBC_RUNTIME "\"\n";
    static const char footer[] = "\nsubc_program_end:\n";
    static const char temp_output[] = ".cc-out.XXXXXX";
    static const char temp_assembly[] = ".cc-asm.XXXXXX";
    static const char temp_member[] = ".cc-lib.XXXXXX";
    const char *slash, *source = sources[0];
    char default_output[PATH_MAX], assembly[96], target[96], member[96];
    char source_path[PATH_MAX], output_path[PATH_MAX];
    char *assembler[8];
    int index, module = 0, fd = -1, result = 1, has_target = 0, has_assembly = 0;
    size_t length;

    if ((mode == 'E' || mode == 'M') && !output)
        return translate(source, mode, 0, -1, subc, last);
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
    if (!*output) goto invalid_output;
    for (index = 0; index < count; index++) {
        source = sources[index];
        if (!strcmp(source, output) ||
            (realpath(source, source_path) && realpath(output, output_path) &&
             !strcmp(source_path, output_path)))
            goto invalid_output;
    }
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
        memcpy(member, output, length);
        fd = mkstemp(assembly);
        if (fd < 0) goto failure;
        has_assembly = 1;
    }
    if (mode == 'c' && (write(fd, object, sizeof(object) - 1) != sizeof(object) - 1 ||
        write(fd, "\n", 1) != 1))
        goto failure;
    if (!mode || mode == 'S') {
        if (write(fd, header, sizeof(header) - 1) != sizeof(header) - 1)
            goto failure;
    }
    for (index = 0; index < count; index++) {
        source = sources[index];
        if (module >= 999) {
            fputs("cc: too many link modules\n", stderr);
            result = 1;
            goto cleanup;
        }
        if (!mode && has_suffix(basename_of(source), ".a")) {
            memcpy(member + length, temp_member, sizeof(temp_member));
            result = append_archive(source, member, assembly, &module, fd);
        } else if (!mode && has_suffix(basename_of(source), ".o")) {
            result = append_object(source, ++module, fd);
        } else {
            result = translate(source, mode, mode == 'c' ? 999 : ++module, fd, subc, last);
        }
        if (result) goto cleanup;
    }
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

static int resolve_library(const char *name, char *path, const char **directories, int count)
{
    struct stat info;
    const char *directory, *separator;
    int index, length;

    for (index = 0; index < count; index++) {
        directory = directories[index];
        separator = directory[strlen(directory) - 1] == '/' ? "" : "/";
        length = snprintf(path, PATH_MAX, "%s%slib%s.a", directory, separator, name);
        if (length >= 0 && length < PATH_MAX && !stat(path, &info) && S_ISREG(info.st_mode))
            return 0;
    }
    fprintf(stderr, "cc: cannot find library -l%s\n", name);
    return 1;
}

static int link(char **sources, int count, const unsigned char *libraries, int library_count,
    const char **directories, int directory_count, const char *output, char **subc, int last)
{
    char paths[library_count ? library_count : 1][PATH_MAX];
    int index, library = 0;

    for (index = 0; index < count; index++) {
        if (!libraries[index]) continue;
        if (resolve_library(sources[index], paths[library], directories, directory_count))
            return 1;
        sources[index] = paths[library++];
    }
    return compile(sources, count, output, 0, subc, last);
}

int main(int argc, char **argv)
{
    const char *output = NULL, *leaf, *value;
    const char *directories[argc + 2];
    char **sources = argv + 1;
    char definitions[160], *subc[17], *argument;
    unsigned char libraries[argc];
    int directory_count = 0, library_count = 0;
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
            libraries[count] = 0;
            sources[count++] = argument;
            continue;
        }
        if (!strcmp(argument, "--")) {
            operands_only = 1;
            continue;
        }
        for (argument++; *argument; argument++) {
            option = *argument;
            if (option == 'c' || option == 'E' || option == 'M' || option == 'S') {
                if (mode && mode != option) goto usage;
                mode = option;
                continue;
            }
            if (option != 'o' && option != 'D' && option != 'U' && option != 'I' &&
                option != 'L' && option != 'l')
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
            if (option == 'L' || option == 'l') {
                if (!*value) goto usage;
                if (option == 'L') {
                    directories[directory_count++] = value;
                } else {
                    if (strchr(value, '/')) goto usage;
                    libraries[count] = 1;
                    sources[count++] = (char *)value;
                    library_count++;
                }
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
    if (mode && library_count) goto usage;
    if (!count && is_cpp) {
        argument = "-";
        return compile(&argument, 1, output, mode, subc, last);
    }
    if (!count || (mode && count > 1 && (output || mode == 'E'))) goto usage;
    if (mode != 'E') {
        for (index = 0; index < count; index++) {
            if (libraries[index]) continue;
            leaf = basename_of(sources[index]);
            if (!has_suffix(leaf, ".c") &&
                (mode || (!has_suffix(leaf, ".o") && !has_suffix(leaf, ".a"))))
                goto usage;
        }
    }
    if (!mode) {
        directories[directory_count++] = "/usr/lib";
        directories[directory_count++] = "/lib";
        return link(sources, count, libraries, library_count, directories, directory_count,
            output, subc, last);
    }
    for (index = 0; index < count; index++) {
        status = compile(sources + index, 1, output, mode, subc, last);
        if (status >= 128) return status;
        if (status && !result) result = status;
    }
    return result;

usage:
    if (is_cpp)
        fprintf(stderr, "usage: cpp [-o output] [-D name] [-U name] [-I dir] [file]\n");
    else
        fprintf(stderr, "usage: cc [-c|-E|-M|-S] [-o output] [-D name] [-U name] [-I dir] [-L dir] [-l name] file ...\n");
    return 2;
}
