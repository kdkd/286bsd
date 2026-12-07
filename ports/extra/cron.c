#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

int readln(int fd, char *line)
{
    char byte[1];
    int at, n, bad, cr;

    at=0;
    bad=0;
    cr=0;
    while (1) {
        n=read(fd,byte,1);
        if (n<0) return -2;
        if (!n || byte[0]==10) break;
        if (cr) bad=1;
        cr=byte[0]==13;
        if (cr) continue;
        if ((byte[0]<32 && byte[0]!=9) || byte[0]>126 || at==159) bad=1;
        else {
            line[at]=byte[0];
            at=at+1;
        }
    }
    line[at]=0;
    if (bad) return -1;
    return n || at;
}

int match(char *line, char *clock)
{
    char max[5];
    int at, i, val, state, mday, good;

    max[0]=59;
    max[1]=23;
    max[2]=31;
    max[3]=12;
    max[4]=7;
    at=0;
    good=1;
    mday=0;
    while (line[at]==' ' || line[at]==9) at=at+1;
    if (!line[at] || line[at]=='#') return 0;
    for (i=0; i<5; i++) {
        if (line[at]=='*') {
            state=1;
            at=at+1;
        } else {
            if (line[at]<'0' || line[at]>'9') return -1;
            val=0;
            while (line[at]>='0' && line[at]<='9') {
                val=val*10+line[at]-'0';
                if (val>max[i]) return -1;
                at=at+1;
            }
            if (!val && (i==2 || i==3)) return -1;
            if (i==4 && val==7) val=0;
            state=2*(val==clock[i+1]);
        }
        if (line[at]!=' ' && line[at]!=9) return -1;
        while (line[at]==' ' || line[at]==9) at=at+1;
        if (i==2) mday=state;
        else if (i==4) {
            /* An exact day match takes precedence over the other day.
               A wildcard requires the other day field to match. */
            if ((!state && mday<2) || (!mday && state<2)) good=0;
        } else if (!state) good=0;
    }
    if (line[at]!='/') return -1;
    if (good) return at;
    return 0;
}

int run(char *line, int fd)
{
    int status[1];
    char *end=line,*arg;
    int pid;

    while (*end>32) end++;
    arg=end;
    while (*arg==' ' || *arg==9) arg++;
    *end=0;
    if (*arg) {
        end=arg;
        while (*end>32) end++;
        while (*end==' ' || *end==9) *end++=0;
        if (*end) return -1;
    }
    pid=fork();
    if (pid<0) return -1;
    if (!pid) {
        close(fd);
        close(0);
        if (*arg) execl(line,line,arg,0);
        else execl(line,line,0);
        return 127;
    }
    if (waitpid(pid,status,0)!=pid) return -1;
    return status[0];
}

int main(int argc, char **argv)
{
    char clock[7];
    char line[160];
    int once, tick, last, fd, n, at, failed, day;

    once=argc==3 && !strcmp(argv[1],"-n");
    if (!once && (argc!=2 || argv[1][0]=='-')) {
        puts("usage: cron [-n] file");
        return 2;
    }
    last=-1;
    day=-1;
    while (1) {
        if (rtcget(clock)) {
            puts("cron: cannot read clock");
            return 1;
        }
        tick=clock[2]*60+clock[1];
        if (tick==last && day==(clock[6]*12+clock[4])*32+clock[3]) sleep(5);
        else {
            last=tick;
            day=(clock[6]*12+clock[4])*32+clock[3];
            failed=0;
            fd=open(argv[argc-1],O_RDONLY);
            if (fd<0) {
                puts("cron: cannot open crontab");
                failed=1;
            } else {
                n=readln(fd,line);
                while (n && n!=-2) {
                    at=n;
                    if (n>0) at=match(line,clock);
                    if (at<0 || (at>0 && run(&line[at],fd))) {
                        puts("cron: invalid entry or job failed");
                        failed=1;
                    }
                    n=readln(fd,line);
                }
                if (n<0) {
                    puts("cron: cannot read crontab");
                    failed=1;
                }
                close(fd);
            }
            if (once) return failed;
        }
    }
}
