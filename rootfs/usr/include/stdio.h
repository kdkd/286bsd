#ifndef _STDIO_H_
#define _STDIO_H_
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
typedef struct _file FILE;
extern FILE *stdin;
extern FILE *stdout;
extern FILE *stderr;
int puts(const char *);
int fputs(const char *, FILE *);
int putchar(int);
int getchar(void);
int fgetc(FILE *);
int getc(FILE *);
#endif
