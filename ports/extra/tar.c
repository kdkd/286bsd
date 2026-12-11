#include <fcntl.h>
#include <stdio.h>
#include <string.h>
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

int main(int argc, char **argv)
{
    char buf[512];
    char *arguments[9];
    int f=0, at, n, i, value, blocks=0, bytes, zeros=0;

    if (argc>=4 && (!strcmp(argv[1],"-cf") || !strcmp(argv[1],"cf"))) {
        if (argc > 8) {
            write(2, "tar: too many paths\r\n", 21);
            return 2;
        }
        arguments[0] = "pax";
        if (strcmp(argv[2], "-")) {
            arguments[1] = "-wf";
            for (i = 2; i < argc; i++) arguments[i] = argv[i];
            arguments[argc] = 0;
        } else {
            arguments[1] = "-w";
            for (i = 3; i < argc; i++) arguments[i - 1] = argv[i];
            arguments[argc - 1] = 0;
        }
        execvp("pax", arguments);
        return missing_tool("pax");
    }
    n=0;
    if (argc==3) {
        if (!strcmp(argv[1],"-xf") || !strcmp(argv[1],"xf")) {
            arguments[0] = "untar";
            arguments[1] = argv[2];
            arguments[2] = 0;
            execvp("untar", arguments);
            return missing_tool("untar");
        }
        if (!strcmp(argv[1],"-tf") || !strcmp(argv[1],"tf")) n=1;
    }
    if (argc==4 && !strcmp(argv[1],"-xOf")) n=1;
    if (!n) {
        write(2,"usage: tar -tf FILE | -xf FILE | -xOf FILE MEMBER\r\n",51);
        write(2,"       tar -cf ARCHIVE PATH ...\r\n",33);
        return 2;
    }
    if (strcmp(argv[2],"-")!=0) {
        f=open(argv[2],O_RDONLY);
        if (f<0) {
            write(2,"tar: cannot open archive\r\n",26);
            return 1;
        }
    }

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
        if (argc==4) {
            if (buf[156] && buf[156]!='0') continue;
            n=0;
            if (value) {
                i=345;
                while (i<500 && buf[i] && buf[i]==argv[3][n]) {
                    i++;
                    n++;
                }
                if (i<500 && buf[i] || argv[3][n]!='/') continue;
                n++;
            }
            i=0;
            while (i<100 && buf[i] && buf[i]==argv[3][n]) {
                i++;
                n++;
            }
            if (i<100 && buf[i] || argv[3][n]) continue;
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
    if (argc==4) {
        write(2,"tar: member not found\r\n",23);
        return 1;
    }
    return 0;
}
