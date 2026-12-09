#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define NAME_BYTES 48

static int name_start(int ch)
{
    return (ch>='a' && ch<='z') || (ch>='A' && ch<='Z') || ch=='_';
}

static int name_byte(int ch)
{
    return name_start(ch) || (ch>='0' && ch<='9') || ch=='.';
}

static int symbol_word(unsigned char *bytes)
{
    return bytes[0]+(bytes[1]<<8);
}

static int read_record(int fd, unsigned char *bytes, int count)
{
    int i;
    unsigned char ch[1];

    for (i=0; i<count; i++) {
        if (read(fd,ch,1)!=1) return 0;
        bytes[i]=ch[0];
    }
    return 1;
}

static int emit_table(int fd)
{
    int end, pos, used, c, constant, value;
    unsigned char word[4];
    unsigned char ch[1];
    char name[NAME_BYTES];

    end=lseek(fd,0,SEEK_END);
    if (end<5 || end>32767) return 1;
    end-=4;
    if (lseek(fd,end,SEEK_SET)!=end) return 1;
    if (!read_record(fd,word,4)) return 1;
    if (word[2]!=0x53 || word[3]!=0x4d) return 1;
    pos=symbol_word(word);
    if (pos<0 || pos>=end) return 1;
    if (lseek(fd,pos,SEEK_SET)!=pos) return 1;
    while (pos<end) {
        used=0;
        constant=1;
        while (pos<end) {
            if (read(fd,ch,1)!=1) return 1;
            c=ch[0];
            pos++;
            if (!c) break;
            if (used>=NAME_BYTES-1 || !name_byte(c)) return 1;
            if (!used && !name_start(c)) return 1;
            if ((c>='a' && c<='z') || c=='.') constant=0;
            name[used++]=c;
        }
        if (!used || pos+2>end) return 1;
        if (!read_record(fd,word,2)) return 1;
        pos+=2;
        name[used]=0;
        value=symbol_word(word);
        if (constant) printf("%%define %s %d\n",name,value);
        else printf("%s equ %d\n",name,value);
    }
    return 0;
}

int main(int argc, char **argv)
{
    int i, fd, status;

    if (argc<2) {
        fputs("usage: symdefs FILE ...\r\n",stderr);
        return 1;
    }
    for (i=1; i<argc; i++) {
        fd=open(argv[i],O_RDONLY);
        if (fd<0) status=1;
        else {
            status=emit_table(fd);
            close(fd);
        }
        if (status) {
            fputs("symdefs: cannot read symbol table: ",stderr);
            fputs(argv[i],stderr);
            fputs("\r\n",stderr);
            return 1;
        }
    }
    return 0;
}
