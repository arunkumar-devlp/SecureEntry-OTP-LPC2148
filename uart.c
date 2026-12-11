#include <LPC21xx.h>
#include "types.h"
#include "uart.h"
#include "uart_defines.h"

volatile u8 U0_RxBuffer[U0_RX_BUFFER_SIZE];
volatile u16 U0_RxHead = 0;
volatile u16 U0_RxTail = 0;
volatile u8 U0_RxOverflow = 0;

void UART0_ISR(void) __irq
{
    u32 iir;
    u8 lsr, ch;
    u16 nextHead;

    iir = U0IIR;
    (void)iir;

    while(1)
    {
        lsr = U0LSR;
        if((lsr & (1 << DR_BIT)) == 0)
        {
            break;
        }

        ch = U0RBR;

        /* Discard byte if Overrun (OE), Parity (PE), or Framing (FE) error occurred */
        if((lsr & 0x0E) != 0)
        {
            continue;
        }

        nextHead = U0_RxHead + 1;
        if(nextHead >= U0_RX_BUFFER_SIZE)
        {
            nextHead = 0;
        }

        if(nextHead != U0_RxTail)
        {
            U0_RxBuffer[U0_RxHead] = ch;
            U0_RxHead = nextHead;
        }
        else
        {
            U0_RxOverflow = 1;
        }
    }

    VICVectAddr = 0;
}

void UART0_Init(void)
{
    u32 divisor;

    U0_RxHead = 0;
    U0_RxTail = 0;
    U0_RxOverflow = 0;

    PINSEL0 &= ~(0x0F);
    PINSEL0 |= TXD0_PIN | RXD0_PIN;

    U0LCR = WORD_LEN;
    U0LCR |= (1 << DLAB_BIT);

    divisor = DIVISOR;
    U0DLL = divisor & 0xFF;
    U0DLM = (divisor >> 8) & 0xFF;

    U0LCR &= ~(1 << DLAB_BIT);
    U0FCR = 0x07;

#if (U0_RX_INT_EN > 0)
    U0IER = (1 << RDA_INT_EN_BIT);

    VICVectAddr1 = (u32)UART0_ISR;
    VICVectCntl1 = (1 << 5) | U0_VIC_CHNO;
    VICIntEnable = (1 << U0_VIC_CHNO);
#endif
}

void U0_Tx(u8 data)
{
    while(!(U0LSR & (1 << THRE_BIT)));
    U0THR = data;
}

void U0_TxStr(s8 *str)
{
    while(*str)
    {
        U0_Tx(*str);
        str++;
    }
}

void U0_TxU32(u32 num)
{
    u8 digits[10];
    s32 i = 0;

    if(num == 0)
    {
        U0_Tx('0');
        return;
    }

    while(num > 0)
    {
        digits[i++] = (num % 10) + '0';
        num /= 10;
    }

    while(i > 0)
    {
        i--;
        U0_Tx(digits[i]);
    }
}

void U0_TxS32(s32 num)
{
    if(num < 0)
    {
        U0_Tx('-');
        num = -num;
    }
    U0_TxU32((u32)num);
}

void U0_TxF32(f32 num, u32 decimal)
{
    u32 integerPart;
    u32 fractionPart;
    u32 multiplier = 1;
    u32 i;

    if(num < 0)
    {
        U0_Tx('-');
        num = -num;
    }

    integerPart = (u32)num;
    U0_TxU32(integerPart);
    U0_Tx('.');

    for(i = 0; i < decimal; i++)
    {
        multiplier *= 10;
    }

    fractionPart = (u32)((num - integerPart) * multiplier);

    if(decimal > 0)
    {
        u32 temp = multiplier / 10;
        while(temp >= 10 && temp > fractionPart)
        {
            U0_Tx('0');
            temp /= 10;
        }
    }

    U0_TxU32(fractionPart);
}

u8 U0_RxAvailable(void)
{
#if (U0_RX_INT_EN == 0)
    u8 ch, lsr;
    u16 nextHead;

    while(U0LSR & (1 << DR_BIT))
    {
        lsr = U0LSR;
        ch = U0RBR;
        if((lsr & 0x0E) != 0)
        {
            continue;
        }
        nextHead = U0_RxHead + 1;
        if(nextHead >= U0_RX_BUFFER_SIZE)
        {
            nextHead = 0;
        }

        if(nextHead != U0_RxTail)
        {
            U0_RxBuffer[U0_RxHead] = ch;
            U0_RxHead = nextHead;
        }
        else
        {
            U0_RxOverflow = 1;
        }
    }
#endif

    if(U0_RxHead != U0_RxTail)
    {
        return 1;
    }
    return 0;
}

u8 U0_Rx(void)
{
    u8 data;

    while(!U0_RxAvailable());

    data = U0_RxBuffer[U0_RxTail];
    U0_RxTail++;
    if(U0_RxTail >= U0_RX_BUFFER_SIZE)
    {
        U0_RxTail = 0;
    }

    return data;
}

void U0_FlushRx(void)
{
#if (U0_RX_INT_EN > 0)
    U0IER &= ~(1 << RDA_INT_EN_BIT);
#endif

    U0_RxTail = U0_RxHead;
    U0_RxOverflow = 0;

    while(U0LSR & (1 << DR_BIT))
    {
        (void)U0RBR;
    }

#if (U0_RX_INT_EN > 0)
    U0IER |= (1 << RDA_INT_EN_BIT);
#endif
}

s8 *U0_RxStr(void)
{
    static s8 str[100];
    u8 ch;
    u32 i = 0;

    while(i < 99)
    {
        ch = U0_Rx();
        if(ch == '\r' || ch == '\n')
        {
            break;
        }
        str[i++] = ch;
    }

    str[i] = '\0';
    return str;
}

u8 U0_RxOverflowed(void)
{
    return U0_RxOverflow;
}

void U0_ClearRxOverflow(void)
{
    U0_RxOverflow = 0;
}
