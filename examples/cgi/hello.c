#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc != 4) return 1;
    puts("Content-Type: text/plain");
    puts("");
    printf("uid=%d method=%s\n", getuid(), argv[2]);
    printf("query=%s\n", argv[3]);
    return 0;
}
