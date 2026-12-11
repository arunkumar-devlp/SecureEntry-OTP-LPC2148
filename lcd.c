// lcd.c
#include <LPC21xx.h>
#include "types.h"
#include "lcd_defines.h"
#include "lcd.h"
#include "defines.h"
#include "delay.h"

void WriteLCD(u8 byte)
{
    // Clear D0-D7 (P0.8-P0.15) and RW (P0.17)
    IOCLR0 = (0xFFUL << LCD_DATA) | (1UL << LCD_RW);

    // Output continuous 8-bit data on P0.8-P0.15
    IOSET0 = ((u32)byte << LCD_DATA);

    // Pulse Enable (EN = P0.18) HIGH -> LOW
    IOSET0 = (1UL << LCD_EN);
    delay_us(10);
    IOCLR0 = (1UL << LCD_EN);

    delay_ms(2);
}
void CmdLCD(u8 cmd)
{
    IOCLR0 = (1UL << LCD_RS);
    WriteLCD(cmd);
}
void InitLCD(void)
{
    // Force P0.8-P0.15 (PINSEL0[31:16]) and P0.16-P0.18 (PINSEL1[5:0]) to GPIO
    PINSEL0 &= ~(0xFFFF0000UL);
    PINSEL1 &= ~(0x0000003FUL);

    // Configure D0-D7 (P0.8-P0.15) and RS, RW, EN (P0.16-P0.18) as outputs
    IODIR0 |= ((0xFFUL << LCD_DATA) | (1UL << LCD_RS) | (1UL << LCD_RW) | (1UL << LCD_EN));
    IOCLR0  = ((0xFFUL << LCD_DATA) | (1UL << LCD_RS) | (1UL << LCD_RW) | (1UL << LCD_EN));

    delay_ms(20);

    CmdLCD(0x30);
    delay_ms(5);
    CmdLCD(0x30);
    delay_us(200);
    CmdLCD(0x30);

    CmdLCD(MODE_8BIT_2LINE);
    CmdLCD(DSP_ON_CUR_OFF);
    CmdLCD(CLEAR_LCD);
    CmdLCD(SHIFT_CUR_RIGHT);
}
/*void WriteLCD(u8 byte)
{
    u32 busVal = 0;

    // Previous continuous P0.8 to P0.15 code for real hardware:
    //IOCLR0 = (0xFFUL << LCD_DATA) | (1UL << LCD_RW);
    //IOSET0 = ((u32)byte << LCD_DATA);
    

    // Clear D0-D5 (P0.8-P0.13), D7 (P0.15), D6 (P0.19), and RW (P0.17)
    IOCLR0 = (0xBFUL << LCD_DATA) | (1UL << 19) | (1UL << LCD_RW);

    // Output D0-D5 on P0.8-P0.13 and D7 on P0.15
    busVal |= ((u32)(byte & 0xBF) << LCD_DATA);

    // Output D6 (bit 6) on P0.19
    if(byte & (1 << 6))
    {
        busVal |= (1UL << 19);
    }

    IOSET0 = busVal;

    // Pulse Enable (EN = P0.18) HIGH -> LOW
    IOSET0 = (1UL << LCD_EN);
    delay_us(10);
    IOCLR0 = (1UL << LCD_EN);

    delay_ms(2);
}

void CmdLCD(u8 cmd)
{
    IOCLR0 = (1UL << LCD_RS);
    WriteLCD(cmd);
}

void InitLCD(void)
{
  
    // Configure P0.8-P0.13, P0.15, P0.16-P0.19 as GPIO outputs
    PINSEL0 &= ~(0xCFFF0000UL);
    PINSEL1 &= ~(0x000000FFUL);

    IODIR0 |= ((0xBFUL << LCD_DATA) | (1UL << 19) | (1UL << LCD_RS) | (1UL << LCD_RW) | (1UL << LCD_EN));
    IOCLR0  = ((0xBFUL << LCD_DATA) | (1UL << 19) | (1UL << LCD_RS) | (1UL << LCD_RW) | (1UL << LCD_EN));

    delay_ms(20);

    CmdLCD(0x30);
    delay_ms(5);
    CmdLCD(0x30);
    delay_us(200);
    CmdLCD(0x30);

    CmdLCD(MODE_8BIT_2LINE);
    CmdLCD(DSP_ON_CUR_OFF);
    CmdLCD(CLEAR_LCD);
    CmdLCD(SHIFT_CUR_RIGHT);
}*/
void CharLCD(u8 ch)
{
    IOSET0 = (1UL << LCD_RS);
    WriteLCD(ch);
}

void StrLCD(s8 *str)
{
    while(*str)
    {
        CharLCD(*str);
        str++;
    }
}

void U32LCD(u32 n)
{
    u8 a[20];
    s32 i = 0;

    if(n == 0)
    {
        CharLCD('0');
    }
    else
    {
        while(n > 0)
        {
            a[i] = (n % 10) + '0';
            n = n / 10;
            i++;
        }
        for(--i; i >= 0; i--)
        {
            CharLCD(a[i]);
        }
    }
}

void S32LCD(s32 n)
{
    if(n < 0)
    {
        CharLCD('-');
        n = -n;
    }
    U32LCD((u32)n);
}

void F32LCD(f32 fn, u8 nDp)
{
    u32 n;
    s32 i;

    if(fn < 0.0f)
    {
        CharLCD('-');
        fn = -fn;
    }
    n = (u32)fn;
    U32LCD(n);
    CharLCD('.');
    for(i = 0; i < nDp; i++)
    {
        fn = (fn - n) * 10.0f;
        n = (u32)fn;
        CharLCD(n + '0');
    }
}

void BuildCGRAM(u8 *p, u8 nBytes)
{
    s32 i;
    CmdLCD(GOTO_CGRAM_START);
    IOSET0 = (1UL << LCD_RS);
    for(i = 0; i < nBytes; i++)
    {
        WriteLCD(p[i]);
    }
    CmdLCD(GOTO_LINE1_POS0);
}

void LCD_GotoXY(u8 row, u8 col)
{
    if(row == 0)
        CmdLCD(0x80 + col);
    else
        CmdLCD(0xC0 + col);
}

void LCD_StringXY(u8 row, u8 col, s8 *str)
{
    LCD_GotoXY(row, col);
    StrLCD(str);
}

void LCD_CharXY(u8 row, u8 col, u8 ch)
{
    if(row == 0)
        CmdLCD(0x80 + col);
    else
        CmdLCD(0xC0 + col);

    CharLCD(ch);
}
