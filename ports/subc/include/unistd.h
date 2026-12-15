#ifndef _UNISTD_H
#define _UNISTD_H

extern char *optarg;
extern int opterr;
extern int optind;
extern int optopt;
extern int optreset;

int getopt(int argc, char **argv, char *options);

#endif
