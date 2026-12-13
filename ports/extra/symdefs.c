#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define NAME_BYTES 48
#define LINE_BYTES (NAME_BYTES + 16)
#define COPY_BYTES 256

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
    int taken;

    while (count) {
        taken=read(fd,bytes,count);
        if (taken<=0) return 0;
        bytes+=taken;
        count-=taken;
    }
    return 1;
}

/* The cursor holds the next byte and the length of the buffered read. */
static int next_sym_byte(int fd, unsigned char *block, int *cursor)
{
    int pos=cursor[0];

    if (pos==cursor[1]) {
        cursor[1]=read(fd,block,COPY_BYTES);
        if (cursor[1]<=0) return -1;
        pos=0;
    }
    cursor[0]=pos+1;
    return block[pos];
}

static int write_record(char *bytes, int count)
{
    int sent=0, wrote;

    while (sent<count) {
        wrote=write(1,&bytes[sent],count-sent);
        if (wrote<=0) return 0;
        sent+=wrote;
    }
    return 1;
}

static int table_start(int fd, int end)
{
    int pos;
    unsigned char word[4];

    if (end<5 || end>32767) return -1;
    if (lseek(fd,end-4,SEEK_SET)!=end-4) return -1;
    if (!read_record(fd,word,4)) return -1;
    if (word[2]!=0x53 || word[3]!=0x4d) return -1;
    pos=symbol_word(word);
    if (pos<0 || pos>=end-4) return -1;
    return pos;
}

static int copy_payload(int fd)
{
    int end, left, count, taken;
    char payload[COPY_BYTES];

    end=lseek(fd,0,SEEK_END);
    left=table_start(fd,end);
    if (left<0 || lseek(fd,0,SEEK_SET)!=0) return 1;
    while (left) {
        count=left;
        if (count>COPY_BYTES) count=COPY_BYTES;
        taken=read(fd,payload,count);
        if (taken<=0) return 1;
        if (!write_record(payload,taken)) return 2;
        left-=taken;
    }
    return 0;
}

static int emit_table(int fd)
{
    int end, pos, used, c, constant, value, length;
    int cursor[2]={0,0};
    unsigned char block[COPY_BYTES];
    char name[NAME_BYTES];
    char line[LINE_BYTES];

    end=lseek(fd,0,SEEK_END);
    pos=table_start(fd,end);
    if (pos<0) return 1;
    end-=4;
    if (lseek(fd,pos,SEEK_SET)!=pos) return 1;
    while (pos<end) {
        used=0;
        constant=1;
        while (pos<end) {
            c=next_sym_byte(fd,block,cursor);
            if (c<0) return 1;
            pos++;
            if (!c) break;
            if (used>=NAME_BYTES-1 || !name_byte(c)) return 1;
            if (!used && !name_start(c)) return 1;
            if ((c>='a' && c<='z') || c=='.') constant=0;
            name[used++]=c;
        }
        if (!used || end-pos<2) return 1;
        value=next_sym_byte(fd,block,cursor);
        if (value<0) return 1;
        c=next_sym_byte(fd,block,cursor);
        if (c<0) return 1;
        pos+=2;
        name[used]=0;
        value+=c<<8;
        if (constant) length=snprintf(line,sizeof(line),"%%define %s %d\n",name,value);
        else length=snprintf(line,sizeof(line),"%s equ %d\n",name,value);
        if (length<=0 || length>=sizeof(line) || !write_record(line,length)) return 2;
    }
    return 0;
}

int main(int argc, char **argv)
{
    int i, fd, status, extract;

    if (argc<2) {
        fputs("usage: symdefs FILE ... | symdefs -x FILE\r\n",stderr);
        return 1;
    }
    i=1;
    extract=strcmp(argv[i],"-x")==0;
    if (extract) {
        if (argc!=3) {
            fputs("usage: symdefs -x FILE\r\n",stderr);
            return 1;
        }
        i++;
    }
    for (; i<argc; i++) {
        fd=open(argv[i],O_RDONLY);
        if (fd<0) status=1;
        else {
            if (extract) status=copy_payload(fd);
            else status=emit_table(fd);
            close(fd);
        }
        if (status==2) {
            fputs("symdefs: cannot write output\r\n",stderr);
            return 1;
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
