#ifndef UART_H
#define UART_H

#include "types.h"

/* Initialization */
void UART0_Init(void);

/* Transmit */
void U0_Tx(u8);
void U0_TxStr(s8 *);
void U0_TxU32(u32);
void U0_TxS32(s32);
void U0_TxF32(f32, u32);

/* Receive */
u8 U0_Rx(void);
s8 *U0_RxStr(void);
u8 U0_RxAvailable(void);
void U0_FlushRx(void);
u8 U0_RxOverflowed(void);
void U0_ClearRxOverflow(void);

#endif
