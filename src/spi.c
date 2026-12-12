// spi.c

#include <LPC21xx.h>
#include "types.h"
#include "spi_defines.h"

/*void Init_SPI0(void)
{
    // P0.4=SCK0, P0.5=MISO0, P0.6=MOSI0: function 01. 
    PINSEL0 &= ~(0x3FUL << 8);
    PINSEL0 |= SCK0 | MISO0 | MOSI0;

    S0SPCCR = 14;

    // SPI Mode 0, Master, MSB first
    S0SPCR = (1 << MSTR_BIT);

    // CS = P0.7, initially HIGH
    IOSET0 = 1 << CS;
    IODIR0 |= 1 << CS;
}*/
void Init_SPI0(void)
{
    /* P0.4=SCK0, P0.5=MISO0, P0.6=MOSI0, P0.7=GPIO */
    PINSEL0 &= ~(0xFFUL << 8);
    PINSEL0 |= SCK0 | MISO0 | MOSI0;

    /* Drive P0.7 (CS) HIGH first */
    IOSET0 = (1UL << CS);
    IODIR0 |= (1UL << CS);

    S0SPCCR = 16;

    /* Enable SPI0 Master Mode */
    S0SPCR = (1 << MSTR_BIT);
}


u8 SPI0(u8 dat)
{
    S0SPDR = dat;

    while(((S0SPSR >> SPIF_BIT) & 1) == 0);

    return S0SPDR;
}
