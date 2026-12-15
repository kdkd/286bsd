#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

int badresp(void)
{
    write(2,"fetch: invalid or incomplete HTTP response\r\n",44);
    return 1;
}

int ioerror(void)
{
    write(2,"fetch: connection or output failed\r\n",36);
    return 1;
}

static int output_error(char *destination)
{
    if (!strcmp(destination, "-"))
        fputs("fetch: cannot write standard output\r\n", stderr);
    else
        fprintf(stderr, "fetch: cannot write output %s\r\n", destination);
    return 1;
}

static int send_all(int fd, char *data, int size)
{
    int sent;

    while (size > 0) {
        sent = write(fd, data, size);
        if (sent < 1) return 1;
        data += sent;
        size -= sent;
    }
    return 0;
}

/* Stage a named download in the destination directory for rename. */
static int open_output(char *temp, char *destination)
{
    char *slash = strrchr(destination, '/');
    int prefix = slash ? slash - destination + 1 : 0;
    if (prefix > 60) return -1;
    memcpy(temp, destination, prefix);
    strcpy(temp + prefix, ".f0");
    temp[prefix + 2] = 'a' + (getpid() & 15);
    if (!strcmp(temp, destination)) return -1;
    return open(temp, O_WRONLY | O_CREAT | O_EXCL, 0644);
}

static int ftp_output(char *host, char *port, char *path, char *destination)
{
    char temp[64];
    int status[1], fd, pid, closed;

    fd=open_output(temp,destination);
    if (fd<0) return output_error(destination);
    pid=fork();
    if (!pid) {
        if (dup2(fd,1)!=1) return ioerror();
        close(fd);
        execl("/spool/bin/ftpget","ftpget","get",host,port,path,0);
        execl("/usr/local/bin/ftpget","ftpget","get",host,port,path,0);
        return ioerror();
    }
    closed=close(fd);
    if (pid>0 && waitpid(pid,status,0)==pid && !status[0]) {
        if (!closed && !rename(temp,destination)) return 0;
        output_error(destination);
    }
    unlink(temp);
    return 1;
}

enum {
    CHUNK_SIZE, CHUNK_SIZE_WS, CHUNK_EXTENSION, CHUNK_SIZE_LF,
    CHUNK_DATA, CHUNK_DATA_CR, CHUNK_DATA_LF,
    CHUNK_TRAILER, CHUNK_TRAIL_LF, CHUNK_DONE
};

enum { WRITE_FAILED = -2, READ_FAILED = -3 };

static int chunk_state, chunk_low, chunk_high;
static int chunk_digits, chunk_line;

/* Return 1 at the last trailer and -1 for a format error. */
static int copy_chunks(int out, char *p, int n)
{
    int byte, hex, span;

    while (n) {
        if (chunk_state == CHUNK_DATA) {
            span = n;
            if (!chunk_high && chunk_low >= 0 && span > chunk_low)
                span = chunk_low;
            if (send_all(out, p, span)) return WRITE_FAILED;
            p += span;
            n -= span;
            if (chunk_low >= 0 && chunk_low < span) chunk_high--;
            chunk_low -= span;
            if (!(chunk_low | chunk_high)) chunk_state = CHUNK_DATA_CR;
            continue;
        }

        byte = *p++ & 255;
        n--;
        if (chunk_state <= CHUNK_SIZE_WS) {
            hex = -1;
            if (chunk_state == CHUNK_SIZE) {
                if (byte >= '0' && byte <= '9') hex = byte - '0';
                else if ((byte | 32) >= 'a' && (byte | 32) <= 'f')
                    hex = (byte | 32) - 'a' + 10;
            }
            if (hex >= 0) {
                if ((chunk_high & 0xf000) || ++chunk_line > 383) return -1;
                chunk_high = (chunk_high << 4) | (chunk_low >> 12 & 15);
                chunk_low = (chunk_low << 4) | hex;
                chunk_digits = 1;
                continue;
            }
            if (!chunk_digits) return -1;
            if (byte == ' ' || byte == '\t') {
                if (++chunk_line > 383) return -1;
                chunk_state = CHUNK_SIZE_WS;
            } else if (byte == ';') chunk_state = CHUNK_EXTENSION;
            else if (byte == '\r') chunk_state = CHUNK_SIZE_LF;
            else return -1;
        } else if (chunk_state == CHUNK_EXTENSION || chunk_state == CHUNK_TRAILER) {
            if (byte == '\r') {
                chunk_state++;
            } else if ((byte < ' ' && byte != '\t') || byte == 127 ||
                ++chunk_line > 383) return -1;
        } else if (chunk_state == CHUNK_DATA_CR) {
            if (byte != '\r') return -1;
            chunk_state = CHUNK_DATA_LF;
        } else {
            if (byte != '\n') return -1;
            if (chunk_state == CHUNK_SIZE_LF)
                chunk_state = (chunk_low | chunk_high) ? CHUNK_DATA : CHUNK_TRAILER;
            else if (chunk_state == CHUNK_DATA_LF)
                chunk_state = CHUNK_SIZE;
            else if (!chunk_line) {
                chunk_state = CHUNK_DONE;
                return 1;
            } else chunk_state = CHUNK_TRAILER;
            chunk_line = 0;
            chunk_digits = 0;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    char temp[64], buf[256];
    char *destination, *separator;
    int fd, out=1, count, result=0, closed, take;
    int chunked=argc==3, framed=0, low=0, high=0;

    if (argc==5) return ftp_output(argv[1],argv[2],argv[3],argv[4]);
    if (!chunked && argc!=4) return ioerror();
    fd=argv[2][0]-'0';
    if (fd<3 || fd>9) return ioerror();
    destination=argv[1];
    if (!chunked && argv[3][0]) {
        if (argv[3][0]=='r') {
            execv("/spool/bin/fetch-range",argv);
            execv("/usr/local/bin/fetch-range",argv);
            return ioerror();
        }
        separator=strchr(argv[3],':');
        if (!separator) return badresp();
        low=atoi(argv[3]);
        high=atoi(separator+1);
        framed=1;
    }
    if (strcmp(destination,"-")) {
        out=open_output(temp,destination);
        if (out<0) return output_error(destination);
    }
    while (!result) {
        if (framed && !(low | high)) {
            result=1;
            break;
        }
        take=sizeof buf;
        if (framed && !high && low>=0 && low<take) take=low;
        count=read(fd,buf,take);
        if (count<0) result=READ_FAILED;
        else if (!count) result=(chunked || framed) ? -1 : 1;
        else if (chunked) result=copy_chunks(out,buf,count);
        else if (send_all(out,buf,count)) result=WRITE_FAILED;
        else if (framed) {
            if (low>=0 && low<count) high--;
            low-=count;
        }
    }
    if (out>1) {
        closed=close(out);
        if (result==1 && (closed || rename(temp,destination))) {
            unlink(temp);
            return output_error(destination);
        }
        if (result!=1) unlink(temp);
    }
    if (result==-1) return badresp();
    if (result==WRITE_FAILED) return output_error(destination);
    if (result==READ_FAILED) return ioerror();
    return 0;
}
