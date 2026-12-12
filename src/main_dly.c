// delay.c
#include "types.h"
#include "secureentry_config.h"

#if (TARGET_HARDWARE == 1)
    #define US_LOOP 12
    #define MS_LOOP 12000
    #define S_LOOP  12000000
#else
    #define US_LOOP 2
    #define MS_LOOP 1500
    #define S_LOOP  300000
#endif

void delay_us(u32 tdly)
{
    u32 i, j;
    for(i = 0; i < tdly; i++)
    {
        for(j = 0; j < US_LOOP; j++);
    }
}

void delay_ms(u32 tdly)
{
    u32 i, j;
    for(i = 0; i < tdly; i++)
    {
        for(j = 0; j < MS_LOOP; j++);
    }
}

void delay_s(u32 tdly)
{
    u32 i, j;
    for(i = 0; i < tdly; i++)
    {
        for(j = 0; j < S_LOOP; j++);
    }
}
