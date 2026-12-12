#include <LPC21xx.h>
#include "types.h"
#include "eint.h"

/* LPC2124 / LPC2148 VIC: EINT1 -> Channel 15 */
#define EINT1_CH    15

volatile u8 edit_request = 0;

void Init_EINT(void)
{
    /* P0.3 -> EINT1 (PINSEL0 bits 7:6 = 11) */
    PINSEL0 &= ~(3UL << 6);
    PINSEL0 |=  (3UL << 6);

    /* Configure edge-triggered, falling-edge first */
    EXTMODE  |=  (1UL << 1);
    EXTPOLAR &= ~(1UL << 1);

    /* Clear any spurious EINT1 flag after changing EXTMODE/EXTPOLAR */
    EXTINT = (1UL << 1);

    /* Configure EINT1 as IRQ on VIC Slot 0 */
    VICIntSelect &= ~(1UL << EINT1_CH);
    VICVectAddr0  = (unsigned)eint1_isr;
    VICVectCntl0  = (1UL << 5) | EINT1_CH;
    VICIntEnable  = (1UL << EINT1_CH);
}

void eint1_isr(void) __irq
{
    edit_request = 1;
    EXTINT = (1UL << 1);
    VICVectAddr = 0;
}
