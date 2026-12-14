#include <stdio.h>
#ifndef BSD286_DEMO
#error configure did not pass BSD286_DEMO
#endif
#if !defined(HAVE_STRING_H) || !defined(HAVE_SYS_STAT_H)
#error configure did not detect the base system headers
#endif
int main(void)
{
    printf("Configured value %d\n", BSD286_DEMO);
    return BSD286_DEMO != 286;
}
