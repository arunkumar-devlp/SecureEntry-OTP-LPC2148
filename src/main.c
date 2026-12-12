// main.c
#include <LPC21xx.h>

#include "types.h"
#include "lcd.h"
#include "lcd_defines.h"
#include "kpm.h"
#include "delay.h"
#include "spi.h"
#include "spi_eeprom.h"
#include "user.h"
#include "eint.h"
#include "switch.h"
#include "uart.h"
#include "gsm.h"
#include "rtc.h"
#include "otp.h"
#include "door.h"
#include "door_cgram.h"

static u8 ConnectGSM(void)
{
    if(!GSM_Init())
    {
        CmdLCD(CLEAR_LCD);
        LCD_StringXY(0, 0, (s8 *)"GSM INIT FAILED");
        LCD_StringXY(1, 0, (s8 *)"RETRYING...");
        delay_s(2);
        return 0;
    }

    CmdLCD(CLEAR_LCD);
    LCD_StringXY(0, 0, (s8 *)"GSM NETWORK");
    LCD_StringXY(1, 0, (s8 *)"CHECKING...");

    if(GSM_CheckNetwork())
    {
        CmdLCD(CLEAR_LCD);
        LCD_StringXY(0, 0, (s8 *)"GSM CONNECTED");
        LCD_StringXY(1, 0, (s8 *)"SMS READY");
        delay_s(1);
        return 1;
    }

    CmdLCD(CLEAR_LCD);
    LCD_StringXY(0, 0, (s8 *)"NETWORK NOT READY");
    LCD_StringXY(1, 0, (s8 *)"WILL RETRY...");
    delay_s(2);
    return 0;
}

int main(void)
{
    u8 gsmReady = 0;
    s32 d, m, y;

    // Basic LCD and Keypad initialization
    InitLCD();
    Init_KPM();

    // Immediate RTC initialization
    RTC_Init();
    GetRTCDateInfo(&d, &m, &y);
    if(y < 2026 || m == 0 || d == 0)
    {
        SetRTCDateInfo(28, 11, 2026);   // 28 Nov 2026
        SetRTCTimeInfo(12, 21, 0);      // 12:21:00
        SetRTCDay(6);                   // Saturday
    }

    // Switch and External Interrupt (EINT1 on P0.3) initialization
    Switch_Init();
    Init_EINT();

    // UART0 initialization at 9600 baud for GSM module
    UART0_Init();

    // OTP and SPI0 initialization
    OTP_Init();
    Init_SPI0();

    // Default user records initialization in 25LC512 EEPROM
    InitializeUsers();

    // Door motor and custom CGRAM icons initialization
    Door_Init();
    Door_CGRAM_Init();

    // Startup welcome message
    CmdLCD(CLEAR_LCD);
    LCD_StringXY(0, 1, (s8 *)" SECURE DOOR");
    LCD_StringXY(1, 0, (s8 *)" ENTRY SECURITY");
    delay_s(1);

    // Initial GSM modem and network check
    gsmReady = ConnectGSM();

    // Main application loop
    while(1)
    {
        // User management mode triggered by EINT1 switch interrupt
        if(edit_request)
        {
            delay_ms(250);          // Debounce mechanical switch
            EXTINT = (1 << 1);      // Clear any bounced EINT1 flag
            edit_request = 0;       // Clear request flag cleanly
            UserManagement();

            // Clear any accidental press during exit
            delay_ms(200);
            EXTINT = (1 << 1);
            edit_request = 0;
        }
        else if(gsmReady)
        {
            // Process remote BLOCK/UNBLOCK SMS commands
            ProcessBackgroundSMS(0);

            // Normal two-step User ID + Password + OTP login flow
            Login();
        }
        else
        {
            // Retry GSM connection if network was not ready at boot
            gsmReady = ConnectGSM();
        }
    }
}
