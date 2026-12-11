#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

int badarc(void)
{
    write(2, "tar: incomplete or invalid archive\r\n", 36);
    return 1;
}

static int missing_tool(char *program)
{
    write(2, "tar: cannot execute ", 20);
    write(2, program, strlen(program));
    write(2, "\r\n", 2);
    return 1;
}

static int read_archive(int f, char *member)
{
    char buf[512];
    int at, n, i, value, blocks=0, bytes, zeros=0;

    for (;;) {
        at=0;
        while (at<512) {
            n=read(f,&buf[at],512-at);
            if (n<1) return badarc();
            at=at+n;
        }
        if (blocks) {
            blocks--;
            if (zeros<0) {
                n=512;
                if (!blocks && bytes) n=bytes;
                at=0;
                while (at<n) {
                    i=write(1,&buf[at],n-at);
                    if (i<1) return badarc();
                    at=at+i;
                }
                if (!blocks) return 0;
            }
            continue;
        }
        i=0;
        while (i<512 && !buf[i]) i++;
        if (i==512) {
            zeros++;
            if (zeros==2) break;
            continue;
        }
        if (zeros || !buf[0]) return badarc();

        value=0;
        bytes=0;
        for (i=0;i<512;i++) {
            if (i>=148 && i<156) bytes=bytes+32;
            else bytes=bytes+buf[i];
            if (bytes>=512) {
                bytes=bytes-512;
                value++;
            }
        }
        i=148;
        for (;;) {
            at=156;
            if (i==124) at=136;
            while (i<at && buf[i]==' ') i++;
            if (i==at || buf[i]<'0' || buf[i]>'7') return badarc();
            blocks=0;
            n=0;
            while (i<at && buf[i]>='0' && buf[i]<='7') {
                if (blocks>4095) return badarc();
                blocks=blocks*8+n/64;
                n=(n%64)*8+buf[i]-'0';
                i++;
            }
            while (i<at) {
                if (buf[i] && buf[i]!=' ') return badarc();
                i++;
            }
            if (at==136) break;
            if (blocks!=value || n!=bytes) return badarc();
            i=124;
        }
        bytes=n;
        if (bytes) {
            if (blocks==32767) return badarc();
            blocks++;
        }

        value=0;
        if (!strncmp(&buf[257],"ustar",5) && !buf[262] && buf[345]) value=1;
        if (member) {
            if (buf[156] && buf[156]!='0') continue;
            n=0;
            if (value) {
                i=345;
                while (i<500 && buf[i] && buf[i]==member[n]) {
                    i++;
                    n++;
                }
                if (i<500 && buf[i] || member[n]!='/') continue;
                n++;
            }
            i=0;
            while (i<100 && buf[i] && buf[i]==member[n]) {
                i++;
                n++;
            }
            if (i<100 && buf[i] || member[n]) continue;
            if (!blocks) return 0;
            zeros=-1;
            continue;
        }
        if (value) {
            for (i=345;i<500 && buf[i];i++) {
                n=buf[i];
                if (n<32 || n>126) n='?';
                putchar(n);
            }
            putchar('/');
        }
        for (i=0;i<100 && buf[i];i++) {
            n=buf[i];
            if (n<32 || n>126) n='?';
            putchar(n);
        }
        putchar(10);
    }
    if (member) {
        write(2,"tar: member not found\r\n",23);
        return 1;
    }
    return 0;
}

static void decompress(int input, int output, char *path, int compression)
{
    char *arguments[5];

    close(input);
    if (output!=1) {
        if (dup2(output,1)!=1) exit(1);
        close(output);
    }
    if (compression=='z') {
        arguments[0]="gunzip";
        arguments[1]="-c";
        arguments[2]="--";
        arguments[3]=path;
        arguments[4]=0;
    } else {
        arguments[0]="zcat";
        arguments[1]=path;
        arguments[2]=0;
    }
    execvp(arguments[0],arguments);
    exit(missing_tool(arguments[0]));
}

static int read_compressed(char *path, char *member, int compression)
{
    char padding[128];
    int channel[2], status[1], pid, result, got;

    if (pipe(channel)) return badarc();
    pid=fork();
    if (!pid) decompress(channel[0],channel[1],path,compression);
    close(channel[1]);
    result=1;
    if (pid>0) {
        result=read_archive(channel[0],member);
        if (!result) {
            /* The decoder must reach its trailer even after a member ends. */
            do {
                got=read(channel[0],padding,sizeof(padding));
            } while (got>0);
            result=got<0;
        }
    }
    close(channel[0]);
    if (pid<0) return badarc();
    if (waitpid(pid,status,0)!=pid || status[0]) result=1;
    return result;
}

static int usage(void)
{
    fputs("usage: tar -tf FILE | -xf FILE | -xOf FILE MEMBER\r\n",stderr);
    fputs("       tar -[zZ]tf FILE | -[zZ]xf FILE | -[zZ]xOf FILE MEMBER\r\n",stderr);
    fputs("       tar -cf ARCHIVE PATH ...\r\n",stderr);
    return 2;
}

int main(int argc, char **argv)
{
    char *arguments[9];
    char *options, *member=0;
    int ch, mode=0, file=0, observe=0, compression=0, fd=0, i;

    if (argc<3) return usage();
    options=argv[1];
    if (*options=='-') options++;
    while ((ch=*options++)) {
        if (!mode && (ch=='c' || ch=='t' || ch=='x')) mode=ch;
        else if (ch=='f' && !file) file=1;
        else if (ch=='O' && !observe) observe=1;
        else if (!compression && (ch=='z' || ch=='Z')) compression=ch;
        else return usage();
    }
    if (!file || !mode) return usage();
    if (mode=='c') {
        if (observe || compression || argc<4) return usage();
        if (argc>8) {
            write(2,"tar: too many paths\r\n",21);
            return 2;
        }
        arguments[0]="pax";
        if (strcmp(argv[2],"-")) {
            arguments[1]="-wf";
            for (i=2; i<argc; i++) arguments[i]=argv[i];
            arguments[argc]=0;
        } else {
            arguments[1]="-w";
            for (i=3; i<argc; i++) arguments[i-1]=argv[i];
            arguments[argc-1]=0;
        }
        execvp("pax",arguments);
        return missing_tool("pax");
    }
    if (observe) {
        if (mode!='x' || argc!=4) return usage();
        member=argv[3];
    } else {
        if (argc!=3) return usage();
        if (mode=='x') {
            arguments[0]="untar";
            arguments[1]=argv[2];
            arguments[2]=0;
            if (compression) {
                arguments[1]=compression=='z' ? "-z" : "-Z";
                arguments[2]=argv[2];
                arguments[3]=0;
            }
            execvp("untar",arguments);
            return missing_tool("untar");
        }
    }
    if (compression) return read_compressed(argv[2],member,compression);
    if (strcmp(argv[2],"-")) {
        fd=open(argv[2],O_RDONLY);
        if (fd<0) {
            write(2,"tar: cannot open archive\r\n",26);
            return 1;
        }
    }
    return read_archive(fd,member);
}
