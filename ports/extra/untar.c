#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

int badarc(void)
{
    write(2,"untar: invalid archive or destination\r\n",39);
    return 1;
}

static int extract(int f)
{
    char buf[512];
    char name[64];
    int out[1];
    int info[3];
    int at, n, i, value, preserve, executable, blocks=0, bytes, zeros=0;

    if (!getcwd(buf,64)) return badarc();
    preserve=!strncmp(buf,"/usr",4) || !strncmp(buf,"/spool",6);

    for (;;) {
        at=0;
        while (at<512) {
            n=read(f,&buf[at],512-at);
            if (n<1) {
                if (blocks) unlink(name);
                return badarc();
            }
            at=at+n;
        }
        if (blocks) {
            blocks--;
            n=512;
            if (!blocks && bytes) n=bytes;
            at=0;
            while (at<n) {
                i=write(out[0],&buf[at],n-at);
                if (i<1) {
                    unlink(name);
                    return badarc();
                }
                at=at+i;
            }
            if (!blocks) close(out[0]);
            continue;
        }
        i=0;
        while (i<512 && !buf[i]) i++;
        if (i==512) {
            zeros++;
            if (zeros==2) return 0;
            continue;
        }
        if (zeros || !buf[0]) return badarc();

        /* Keep the checksum and each octal value in units of 512. */
        value=0;
        bytes=256;             /* Treat the eight checksum bytes as spaces. */
        for (i=0;i<512;i++) {
            if (i==148) i=156;
            bytes=bytes+buf[i];
            value=value+(bytes>>9);
            bytes=bytes&511;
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
        if (blocks>=128) return badarc();
        if (bytes) blocks++;
        if (buf[156] && buf[156]!='0' && buf[156]!='5') return badarc();
        if (blocks && buf[156]=='5') return badarc();
        i=107;
        while (i>102 && buf[i]<'0') i--;
        /* Any execute bit in the octal owner, group or other digit. */
        executable=preserve && ((buf[i]|buf[i-1]|buf[i-2])&249)=='1';

        /* Assemble and validate the full name before touching the filesystem. */
        n=0;
        if (!strncmp(&buf[257],"ustar",5) && !buf[262] && buf[345]) {
            for (i=345;i<500 && buf[i];i++) {
                if (n>=62) return badarc();
                name[n]=buf[i];
                n++;
            }
            name[n]='/';
            n++;
        }
        for (i=0;i<100 && buf[i];i++) {
            if (n>=63) return badarc();
            name[n]=buf[i];
            n++;
        }
        name[n]=0;
        if (!n || name[0]=='/') return badarc();
        for (i=0;i<n;i++) {
            if (name[i]=='.' && name[i+1]=='.' && (!i || name[i-1]=='/') &&
                (!name[i+2] || name[i+2]=='/')) return badarc();
        }

        for (i=1;i<n;i++) {
            if (name[i]!='/') continue;
            name[i]=0;
            if (mkdir(name,0755) && (stat(name,info) || (info[0]&S_IFMT)!=S_IFDIR)) return badarc();
            name[i]='/';
        }
        if (buf[156]=='5') {
            if (mkdir(name,0755) && (stat(name,info) || (info[0]&S_IFMT)!=S_IFDIR)) return badarc();
        } else {
            out[0]=open(name,O_WRONLY|O_CREAT|O_EXCL,0644);
            if (out[0]<0) return badarc();
            if (executable && chmod(name,0755)) {
                close(out[0]);
                unlink(name);
                return badarc();
            }
            if (!blocks) close(out[0]);
        }
    }
}

static void decompress(int input, int output, char *path, int gzip)
{
    char *arguments[5];

    close(input);
    if (output!=1) {
        if (dup2(output,1)!=1) exit(1);
        close(output);
    }
    if (gzip) {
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
    fprintf(stderr,"untar: cannot execute %s\r\n",arguments[0]);
    exit(1);
}

static int cannot_enter(char *directory)
{
    fprintf(stderr,"untar: cannot enter %s\r\n",directory);
    return 1;
}

static int unpack_stream(char *path, int gzip, char *directory)
{
    char padding[128];
    int info[3];
    int channel[2], status[1], pid, result, got;

    if (directory && (stat(directory,info) || (info[0]&S_IFMT)!=S_IFDIR))
        return cannot_enter(directory);
    if (pipe(channel)) return badarc();
    pid=fork();
    if (!pid) decompress(channel[0],channel[1],path,gzip);
    close(channel[1]);
    result=1;
    if (pid>0 && directory && chdir(directory)) cannot_enter(directory);
    else if (pid>0) {
        result=extract(channel[0]);
        if (!result) {
            /* Consume padding so the decoder can verify the trailer. */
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

int main(int argc, char **argv)
{
    int f=0, index=1, gzip=-1;
    char *option, *archive, *directory=0;

    if (argc>2) {
        option=argv[1];
        if (!strcmp(option,"-z") || !strcmp(option,"-Z")) {
            gzip=option[1]=='z';
            index++;
        }
    }
    if (argc==index+3 && !strcmp(argv[index+1],"-C")) directory=argv[index+2];
    else if (argc!=index+1) {
        fputs("usage: untar [-zZ] ARCHIVE [-C DIR]\r\n",stderr);
        return 2;
    }
    archive=argv[index];
    if (gzip>=0) return unpack_stream(archive,gzip,directory);
    if (strcmp(archive,"-")) {
        f=open(archive,O_RDONLY);
        if (f<0) return badarc();
    }
    if (directory && chdir(directory)) return cannot_enter(directory);
    return extract(f);
}
