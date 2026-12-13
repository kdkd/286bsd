enum { FTP_TRANSFER_REJECTED = 2 };

static int open_socket(char *addr)
{
    int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0) return -1;
    if (connect(fd,(const struct sockaddr *)addr,16)) {
        close(fd);
        return -1;
    }
    return fd;
}

static int send_command(int fd, char *command, char *path)
{
    char buf[160];
    int i, n;

    strcpy(buf,command);
    i=strlen(buf);
    if (*path) {
        buf[i++]=' ';
        while (*path) {
            n=*path++;
            if (i==158 || n<32 || n>126) return 0;
            buf[i++]=n;
        }
    }
    buf[i++]=13;
    buf[i++]=10;
    return write(fd,buf,i)==i;
}

static int transfer(int ctrl, char *addr, int mode, char *path, int local)
{
    char buf[160];
    char *command;
    int data, n, port, i, input, output;

    if (mode==FTP_STAT) {
        if (send_command(ctrl,"SIZE",path) && reply(ctrl,FTP_SIZE)) return 0;
        return failure();
    }
    if (write(ctrl,"EPSV\r\n",6)!=6) return failure();
    port=reply(ctrl,FTP_EPSV);
    if (!port) {
        if (write(ctrl,"PASV\r\n",6)!=6) return failure();
        port=reply(ctrl,FTP_PASV);
    }
    if (!port) return failure();
    /* Use the connected server's address with the passive port. */
    addr[2]=port>>8;
    addr[3]=port;
    data=open_socket(addr);
    if (data<0) return failure();
    if (mode==FTP_PUT) command="STOR";
    else if (mode==FTP_NAMES) command="NLST";
    else if (mode==FTP_DETAILS) command="LIST";
    else command="RETR";
    if (!send_command(ctrl,command,path)) {
        close(data);
        return failure();
    }
    n=reply(ctrl,FTP_REPLY);
    if (n!=125 && n!=150) {
        int status = failure();

        /* A 421 reply closes the control connection. */
        if (!close(data) && n>=400 && n<600 && n!=421)
            return FTP_TRANSFER_REJECTED;
        return status;
    }
    input=data;
    output=local;
    if (mode==FTP_PUT) {
        input=local;
        output=data;
    }
    while (1) {
        n=read(input,buf,160);
        if (n<0) return failure();
        if (!n) break;
        port=0;
        while (port<n) {
            i=write(output,&buf[port],n-port);
            if (i<1) return failure();
            port=port+i;
        }
    }
    if (close(data)) return failure();
    n=reply(ctrl,FTP_REPLY);
    if (n!=226 && n!=250) return failure();
    return 0;
}

static int session_line(char *line, int terminal, int *skip_lf)
{
    unsigned char ch;
    int used = 0, overlong = 0;

    if (terminal) write(1, "ftp> ", 5);
    for (;;) {
        int n = read(0, &ch, 1);
        if (n < 0) return -1;
        if (!n || (terminal && ch == 4)) {
            if (!used) return 0;
            break;
        }
        if (*skip_lf) {
            *skip_lf = 0;
            if (ch == 10) continue;
        }
        if (ch == 10 || ch == 13) {
            *skip_lf = ch == 13;
            if (terminal) write(1, "\r\n", 2);
            break;
        }
        if (terminal && (ch == 8 || ch == 127)) {
            if (used) {
                used--;
                write(1, "\b \b", 3);
            }
            continue;
        }
        if (ch == 9) ch = ' ';
        if (ch < 32 || ch > 126 || used == 159) {
            overlong = 1;
            continue;
        }
        line[used++] = ch;
        if (terminal) write(1, &ch, 1);
    }
    line[used] = 0;
    if (overlong) {
        puts("ftp: invalid or long command");
        return 2;
    }
    return 1;
}

static int session(int ctrl, char *addr)
{
    char line[160];
    char *verb, *path, *local;
    int mode, fd, status, terminal, skip_lf = 0, failed = 0;

    terminal=isatty(0);
    while (1) {
        status = session_line(line, terminal, &skip_lf);
        if (status < 0) return failure();
        if (!status) break;
        if (status > 1) continue;
        verb=line;
        while (*verb==' ') verb++;
        if (!*verb) continue;
        path=verb;
        while (*path && *path!=' ') path++;
        if (*path) *path++=0;
        while (*path==' ') path++;
        if (!strcmp(verb,"quit") || !strcmp(verb,"bye")) break;
        if (!strcmp(verb,"pwd") || !strcmp(verb,"cd")) {
            if (!send_command(ctrl,*verb=='p' ? "PWD" : "CWD",path) ||
                !reply(ctrl,FTP_PRINT)) return failure();
            continue;
        }
        if (!strcmp(verb,"get")) mode=FTP_GET;
        else if (!strcmp(verb,"put")) mode=FTP_PUT;
        else if (!strcmp(verb,"ls")) mode=FTP_NAMES;
        else if (!strcmp(verb,"dir")) mode=FTP_DETAILS;
        else if (!strcmp(verb,"size")) mode=FTP_STAT;
        else {
            puts("Commands: cd pwd ls dir get put size quit");
            continue;
        }
        if (mode==FTP_STAT && !*path) continue;
        fd=1;
        if (mode<FTP_NAMES) {
            local=strrchr(path,'/');
            if (local) local++;
            else local=path;
            if (!*local) continue;
            if (mode==FTP_GET)
                fd=open(local,O_WRONLY|O_CREAT|O_EXCL,0666);
            else fd=open(path,O_RDONLY);
            if (fd<0) {
                puts("ftp: cannot open local file");
                continue;
            }
            if (mode==FTP_PUT) path=local;
        }
        status=transfer(ctrl,addr,mode,path,fd);
        if (mode<FTP_NAMES) {
            if (close(fd)) status=1;
            if (status && mode==FTP_GET && unlink(local)) return failure();
        }
        if (status == FTP_TRANSFER_REJECTED) failed = 1;
        else if (status) return status;
    }
    if (send_command(ctrl,"QUIT","")) reply(ctrl,FTP_REPLY);
    return failed;
}

int main(int argc, char **argv)
{
    char addr[16];
    int ctrl, mode=FTP_GET, first=1, i, n, port, interactive=0;

    interactive=argc==2 || argc==3;
    if (argc==5) {
        first=2;
        if (!strcmp(argv[1],"put")) mode=FTP_PUT;
        else if (!strcmp(argv[1],"ls")) mode=FTP_NAMES;
        else if (!strcmp(argv[1],"dir")) mode=FTP_DETAILS;
        else if (!strcmp(argv[1],"size")) mode=FTP_STAT;
        else if (strcmp(argv[1],"get")) return usage();
    } else if (argc!=4 && !interactive) return usage();
    port=21;
    if (argc>2) {
        port=0;
        for (i=0; argv[first+1][i]; i++) {
            n=argv[first+1][i]-'0';
            if (n<0 || n>9 || port<0 || port>6553 ||
                (port==6553 && n>5)) return usage();
            port=port*10+n;
        }
    }
    if (!port) return usage();
    if (!interactive) {
        n=strlen(argv[first+2]);
        if ((!n && (mode<FTP_NAMES || mode==FTP_STAT)) || n>152) return usage();
        for (i=0; i<n; i++) {
            if (argv[first+2][i]<32 || argv[first+2][i]>126) return usage();
        }
    }
    memset(addr,0,16);
    if (resolve(argv[first],&addr[4])) {
        write(2,"ftpget: cannot resolve host\r\n",29);
        return 1;
    }
    addr[0]=16;
    addr[1]=AF_INET;
    addr[2]=port>>8;
    addr[3]=port;
    ctrl=open_socket(addr);
    if (ctrl<0 || reply(ctrl,FTP_REPLY)!=220) return failure();
    if (!send_command(ctrl,"USER","anonymous")) return failure();
    n=reply(ctrl,FTP_REPLY);
    if (n==331) {
        if (!send_command(ctrl,"PASS","anonymous@")) return failure();
        n=reply(ctrl,FTP_REPLY);
    }
    if (n!=230 || !send_command(ctrl,"TYPE","I") || reply(ctrl,FTP_REPLY)!=200) return failure();
    if (interactive) return session(ctrl,addr);
    return transfer(ctrl,addr,mode,argv[first+2],mode!=FTP_PUT) != 0;
}
