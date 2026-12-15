#include <fcntl.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#define FIELD_STAR 1
#define FIELD_MATCH 2
#define MAX_STEP 32767
#define MAX_ARGS 8

static char field_limits[5]={59,23,31,12,7};
static char input[256];
static int input_next, input_length;

int readln(int fd, char *line)
{
    int at, byte, bad, cr;

    at=0;
    bad=0;
    cr=0;
    while (1) {
        if (input_next==input_length) {
            input_length=read(fd,input,sizeof(input));
            input_next=0;
            if (input_length<0) return -2;
            if (!input_length) {
                byte=-1;
                break;
            }
        }
        byte=input[input_next++]&255;
        if (byte==10) break;
        if (cr) bad=1;
        if (byte==13) {
            cr=1;
            continue;
        }
        if ((byte<32 && byte!=9) || byte>126 || at==159) bad=1;
        else {
            line[at]=byte;
            at=at+1;
        }
    }
    line[at]=0;
    if (bad) return -1;
    return byte>=0 || at;
}

int field_number(char *line, int *at, int maximum)
{
    int value=0;
    int limit=maximum/10, tail=maximum%10;
    char digit=line[*at];

    if (digit<'0' || digit>'9') return -1;
    while (digit>='0' && digit<='9') {
        if (value>limit || (value==limit && digit-'0'>tail)) return -1;
        value=value*10+digit-'0';
        *at=*at+1;
        digit=line[*at];
    }
    return value;
}

int field_value(char *line, int *at, int field)
{
    char *names;
    int index=0, value, start=*at;

    if (line[start]>='0' && line[start]<='9')
        return field_number(line,at,field_limits[field]);
    if (field==3) {
        names="janfebmaraprmayjunjulaugsepoctnovdec";
        value=1;
    } else if (field==4) {
        names="sunmontuewedthufrisat";
        value=0;
    } else return -1;
    if (!line[start] || !line[start+1] || !line[start+2]) return -1;
    while (names[index]) {
        if ((line[start]|32)==names[index] &&
            (line[start+1]|32)==names[index+1] &&
            (line[start+2]|32)==names[index+2]) {
            *at=start+3;
            return value;
        }
        index+=3;
        value++;
    }
    return -1;
}

int match_field(char *line, int *at, int field, int value)
{
    int first=field==2 || field==3;
    int last=field_limits[field];
    int low, high, step, range, actual;
    int flags=0;

    if (line[*at]=='*') flags=FIELD_STAR;
    for (;;) {
        range=0;
        if (line[*at]=='*') {
            low=first;
            high=last;
            range=1;
            *at=*at+1;
        } else {
            low=field_value(line,at,field);
            if (low<first) return -1;
            high=low;
            if (line[*at]=='-') {
                *at=*at+1;
                high=field_value(line,at,field);
                if (high<low) return -1;
                range=1;
            }
        }
        step=1;
        if (line[*at]=='/') {
            if (!range) return -1;
            *at=*at+1;
            step=field_number(line,at,MAX_STEP);
            if (step<1) return -1;
        }
        actual=value;
        if (!value && last==7 && high==7 && low>0) actual=7;
        if (actual>=low && actual<=high && (actual-low)%step==0) flags=flags|FIELD_MATCH;
        if (line[*at]!=',') return flags;
        *at=*at+1;
    }
}

static int skip_blanks(char *line, int at)
{
    while (isspace(line[at])) at++;
    return at;
}

int match(char *line, char *clock, int starting)
{
    int at=0, i, state, mday, good=1;

    at=skip_blanks(line,at);
    if (!line[at] || line[at]=='#') return 0;
    if (line[at]=='@') {
        if (strncmp(line+at,"@reboot",7)) return -1;
        at+=7;
        if (!isspace(line[at])) return -1;
        at=skip_blanks(line,at);
        good=starting;
    } else for (i=0; i<5; i++) {
        state=match_field(line,&at,i,clock ? clock[i+1] : 0);
        if (state<0) return -1;
        if (!isspace(line[at])) return -1;
        at=skip_blanks(line,at);
        if (i==2) mday=state;
        else {
            if (i==4) {
                /* An asterisk in either field requires both days to match. */
                if ((state|mday)&FIELD_STAR) state=state&mday;
                else state=state|mday;
            }
            if (!(state&FIELD_MATCH)) good=0;
        }
    }
    if (line[at]!='/') return -1;
    if (!clock || good) return at;
    return 0;
}

int run(char *line, int fd, int execute)
{
    char *args[MAX_ARGS+1];
    char *in=line,*out=line;
    int status[1];
    int argc=0, quote, ch;
    int pid;

    while (*in) {
        if (argc==MAX_ARGS) return -1;
        args[argc++]=out;
        quote=0;
        while (*in) {
            ch=*in;
            if (!quote && (ch==' ' || ch==9)) break;
            in++;
            if (ch==quote) quote=0;
            else if (!quote && (ch==39 || ch==34)) quote=ch;
            else {
                if (ch==92 && quote!=39) {
                    if (!*in) return -1;
                    ch=*in++;
                }
                *out++=ch;
            }
        }
        if (quote) return -1;
        while (*in==' ' || *in==9) in++;
        *out++=0;
    }
    args[argc]=0;
    if (!execute) return 0;
    pid=fork();
    if (pid<0) return -1;
    if (!pid) {
        close(fd);
        close(0);
        execv(args[0],args);
        exit(127);
    }
    if (waitpid(pid,status,0)!=pid) return -1;
    return status[0];
}

int main(int argc, char **argv)
{
    char clock[7];
    char line[160];
    char *when, *path;
    int fd, n, at, failed;
    int once, tick, last=-1, day=-1, today;

    once=0;
    when=clock;
    if (argc==3) {
        if (!strcmp(argv[1],"-c")) {
            once=1;
            when=0;
        }
        else once=!strcmp(argv[1],"-n");
    }
    if (!once && (argc!=2 || argv[1][0]=='-')) {
        puts("usage: cron [-c | -n] file");
        return 2;
    }
    path=argv[argc-1];
    while (1) {
        if (when) {
            if (rtcget(clock)) {
                puts("cron: cannot read clock");
                return 1;
            }
            tick=clock[2]*60+clock[1];
            today=(clock[6]*12+clock[4])*32+clock[3];
            if (tick==last && day==today) {
                sleep(5);
                continue;
            }
        }
        failed=0;
        fd=open(path,O_RDONLY);
        if (fd<0) {
            if (once) puts("cron: cannot open crontab");
            failed=1;
        } else {
            input_next=0;
            input_length=0;
            while ((n=readln(fd,line)) && n!=-2) {
                at=n;
                if (n>0) at=match(line,when,last<0 && !once);
                if (at<0 || (at>0 && run(&line[at],fd,when!=0))) {
                    puts("cron: invalid entry or job failed");
                    failed=1;
                }
            }
            if (n<0) {
                puts("cron: cannot read crontab");
                failed=1;
            }
            close(fd);
        }
        if (once) return failed;
        last=tick;
        day=today;
    }
}
