#ifndef _STDIO_H
#define _STDIO_H

#define FILE int
#define EOF (-1)
#define stdin ((FILE *)1)
#define stdout ((FILE *)2)
#define stderr ((FILE *)3)

FILE *fopen(char *path, char *mode);
int fclose(FILE *stream);
int feof(FILE *stream);
int ferror(FILE *stream);
int fgetc(FILE *stream);
int getchar(void);
int fputc(int ch, FILE *stream);
char *fgets(char *buffer, int size, FILE *stream);
int fputs(char *text, FILE *stream);
int fread(void *buffer, int size, int count, FILE *stream);
int fwrite(void *buffer, int size, int count, FILE *stream);
int puts(char *text);
int putchar(int ch);
int printf(char *format, ...);
int fprintf(FILE *stream, char *format, ...);
int snprintf(char *buffer, int size, char *format, ...);

#endif
