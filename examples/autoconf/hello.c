#include <stdio.h>
#ifndef BSD286_DEMO
#error configure did not pass BSD286_DEMO
#endif
int main(void)
{
    printf("Configured value %d\n", BSD286_DEMO);
    return BSD286_DEMO != 286;
}
