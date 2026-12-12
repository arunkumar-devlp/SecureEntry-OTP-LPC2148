// kpm.c
#include <LPC21xx.h>
#include "types.h"
#include "kpm_defines.h"
#include "defines.h"
#include "lcd_defines.h"
#include "lcd.h"
#include "delay.h"

extern volatile u8 edit_request;

u8 kpmLUT[4][4] =
{
    {'1','2','3','A'},
    {'4','5','6','B'},
    {'7','8','9','C'},
    {'*','0','#','D'}
};

void Init_KPM(void)
{
    // Configure P1.16-P1.19 as output rows, initially LOW
    WRITENIBBLE(IODIR1, ROW0, 15);
    IOCLR1 = (0x0FUL << ROW0);
}

u32 colscan(void)
{
    // 0 -> Key pressed, 1 -> No key pressed
    if(READNIBBLE(IOPIN1, COL0) < 15)
    {
        return 0;
    }
    return 1;
}

u32 rowcheck(void)
{
    u32 rno;

    for(rno = 0; rno < 4; rno++)
    {
        // Atomic row drive: set all rows HIGH, pull only rno LOW
        IOSET1 = (0x0FUL << ROW0);
        IOCLR1 = (1UL << (ROW0 + rno));

        if(colscan() == 0)
        {
            break;
        }
    }

    // Restore all rows LOW
    IOCLR1 = (0x0FUL << ROW0);

    return rno;
}

u32 colcheck(void)
{
    u32 cno;

    for(cno = 0; cno < 4; cno++)
    {
        if(READBIT(IOPIN1, (cno + COL0)) == 0)
        {
            break;
        }
    }

    return cno;
}

u32 keyscan(void)
{
    u32 row, col, key;

    while(1)
    {
        while(colscan());
        delay_ms(20);
        if(colscan())
        {
            continue;
        }

        row = rowcheck();
        col = colcheck();
        if(row >= 4 || col >= 4)
        {
            continue;
        }

        key = kpmLUT[row][col];

        while(!colscan());
        delay_ms(20);
        while(!colscan());

        return key;
    }
}

u32 readnum(void)
{
    u32 num = 0;
    u8 key;

    while(1)
    {
        key = keyscan();
        if(key >= '0' && key <= '9')
        {
            num = (num * 10) + (key - '0');
        }
        else
        {
            break;
        }
    }

    return num;
}

u32 ReadNumLCD(void)
{
    u32 num = 0;
    u8 key;
    u8 digits = 0;
    u8 pos = 0;

    CmdLCD(GOTO_LINE2_POS0);

    while(1)
    {
        key = keyscan();

        if(key >= '0' && key <= '9')
        {
            num = (num * 10) + (key - '0');
            LCD_CharXY(1, pos, key);
            pos++;
            digits++;
        }
        else if(key == KEY_BACKSPACE)
        {
            if(digits > 0)
            {
                num = num / 10;
                digits--;
                pos--;
                LCD_CharXY(1, pos, ' ');
                LCD_GotoXY(1, pos);
            }
        }
        else if(key == KEY_CLEAR)
        {
            num = 0;
            digits = 0;
            pos = 0;
            CmdLCD(GOTO_LINE2_POS0);
            StrLCD((s8 *)"                ");
        }
        else if(key == KEY_ENTER)
        {
            break;
        }
    }

    return num;
}

u32 keyscan_nb(void)
{
    u32 row, col, key;

    if(colscan())
    {
        return 0;
    }

    delay_ms(20);

    if(colscan())
    {
        return 0;
    }

    row = rowcheck();
    col = colcheck();

    if(row >= 4 || col >= 4)
    {
        return 0;
    }

    key = kpmLUT[row][col];

    while(!colscan());
    delay_ms(20);
    while(!colscan());

    return key;
}
