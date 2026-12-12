#ifndef SECUREENTRY_CONFIG_H
#define SECUREENTRY_CONFIG_H

/* ==========================================================
   MASTER TARGET SWITCH
   0 = Proteus / Keil Simulator
   1 = Physical LPC2148 Hardware Kit (Flash Magic)
   ========================================================== */
#define TARGET_HARDWARE     1

/*
 * LPC2148 clock configuration:
 * 12 MHz crystal, CCLK 60 MHz, VPB clock divider /4 -> PCLK = 15 MHz.
 */
#define FOSC_HZ             12000000UL
#define CCLK_HZ             60000000UL
#define PCLK_HZ             15000000UL

/* GSM UART Baud Rate set to 9600 bps */
#define GSM_UART_BAUD       9600UL

#endif
