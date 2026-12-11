#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int badarc(void)
{
    write(2,"untar: invalid archive or destination\r\n",39);
    return 1;
}

int main(int argc, char **argv)
{
    char buf[512];
    char name[64];
    int out[1];
    int f=0, at, n, i, value, blocks=0, bytes, zeros=0;

    if (argc!=2) {
        write(2,"usage: untar ARCHIVE\r\n",22);
        return 2;
    }
    if (strcmp(argv[1],"-")) {
        f=open(argv[1],O_RDONLY);
        if (f<0) return badarc();
    }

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
        if (blocks>=128) return badarc();
        if (bytes) blocks++;
        if (buf[156] && buf[156]!='0' && buf[156]!='5') return badarc();
        if (blocks && buf[156]=='5') return badarc();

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
            if (mkdir(name,0755) && (stat(name,buf) || buf[1]!=64)) return badarc();
            name[i]='/';
        }
        if (buf[156]=='5') {
            if (mkdir(name,0755) && (stat(name,buf) || buf[1]!=64)) return badarc();
        } else {
            out[0]=open(name,O_WRONLY|O_CREAT|O_EXCL,0644);
            if (out[0]<0) return badarc();
            if (!blocks) close(out[0]);
        }
    }
}
