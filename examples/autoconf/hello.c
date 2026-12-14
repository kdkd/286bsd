#include <stdio.h>
#ifndef BSD286_DEMO
#error configure did not pass BSD286_DEMO
#endif
#if !defined(HAVE_STRING_H) || !defined(HAVE_SYS_STAT_H)
#error configure did not detect the base system headers
#endif
#if !defined(SIZEOF_INT) || !defined(SIZEOF_CHAR_P)
#error configure did not measure the C types
#endif
int main(void)
{
    printf("Configured value %d\n", BSD286_DEMO);
    printf("Configured C sizes: int %d, char * %d\n", SIZEOF_INT, SIZEOF_CHAR_P);
    return BSD286_DEMO != 286 || sizeof(int) != SIZEOF_INT ||
        sizeof(char *) != SIZEOF_CHAR_P;
}
