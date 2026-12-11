#include <debug.h>
#include <kernel.h>
#include <stdio.h>

int main(void)
{
    init_scr();
    scr_printf("RETROPLORE TEST ISO BOOTED\n");
    printf("RETROPLORE TEST ISO BOOTED\n");
    fflush(stdout);
    SleepThread();
    return 0;
}
