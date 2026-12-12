//uart_defines.h
#ifndef UART_DEFINES_H
#define UART_DEFINES_H

#include "secureentry_config.h"

/* UART0 PINS: P0.0 -> TXD0, P0.1 -> RXD0 */
#define TXD0_PIN        0x00000001
#define RXD0_PIN        0x00000004

/* CLOCK SETTINGS */
#define FOSC            FOSC_HZ
#define CCLK            CCLK_HZ
#define PCLK            PCLK_HZ
#define BAUD            GSM_UART_BAUD
#define DIVISOR         ((PCLK + (8UL * BAUD)) / (16UL * BAUD))

/* UART SETTINGS */
#define _8BIT           3
#define WORD_LEN        _8BIT
#define DLAB_BIT        7
#define DR_BIT          0
#define THRE_BIT        5
#define TEMT_BIT        6

/* UART INTERRUPTS (RX interrupt enabled per PDF spec) */
#define U0_RX_INT_EN        1
#define U0_TX_INT_EN        0
#define U0_TX_RX_INT_EN     0

#define RDA_INT_EN_BIT      0
#define THRE_INT_EN_BIT     1
#define THRE_INT            1
#define RDA_INT             2

/* VIC SETTINGS: UART0 -> VIC Channel 6, Slot 1 */
#define U0_VIC_CHNO         6
#define U0_VIC_SLOT         1

/* SOFTWARE RX BUFFER */
#define U0_RX_BUFFER_SIZE   512

#endif
