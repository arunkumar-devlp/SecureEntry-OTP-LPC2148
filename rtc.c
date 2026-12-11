#include <LPC21xx.h>
#include "types.h"
#include "rtc.h"
#include "secureentry_config.h"

/*----------------------------------------------------------
            RTC CLOCK SOURCE SELECTION
  0 = Auto-calibrated PCLK prescaler (Physical LPC2148 Kit)
  1 = External 32.768 kHz crystal (Proteus / Keil Simulator)
  ----------------------------------------------------------*/
#if (TARGET_HARDWARE == 1)
    #define USE_EXT_32KHZ   0
#else
    #define USE_EXT_32KHZ   1
#endif

/*----------------------------------------------------------
                    RTC CONTROL BITS
  ----------------------------------------------------------*/
#define RTC_ENABLE      (1 << 0)
#define RTC_RESET       (1 << 1)
#define RTC_CLKSRC_32K  (1 << 4)
#define PCRTC_BIT       (1 << 9)

#if (USE_EXT_32KHZ == 0)
/*----------------------------------------------------------
              AUTO-DETECT ACTIVE PCLK FREQUENCY
  ----------------------------------------------------------*/
static u32 RTC_GetActualPCLK(void)
{
    u32 cclk = FOSC_HZ;
    u32 pclk;
    u32 vpb;

    /* LPC2148 PLLSTAT: Bit 9 = PLLC (Connected), Bit 8 = PLLE (Enabled) */
    if((PLLSTAT & (1 << 9)) && (PLLSTAT & (1 << 8)))
    {
        /* MSEL is bits [4:0] of PLLSTAT; actual multiplier = MSEL + 1 */
        cclk = FOSC_HZ * ((PLLSTAT & 0x1F) + 1);
    }

    /* Read VPBDIV bits [1:0] to determine PCLK divider */
    vpb = VPBDIV & 0x03;
    if(vpb == 0x01)
    {
        pclk = cclk;        /* PCLK = CCLK */
    }
    else if(vpb == 0x02)
    {
        pclk = cclk / 2;    /* PCLK = CCLK / 2 */
    }
    else
    {
        pclk = cclk / 4;    /* PCLK = CCLK / 4 (Default) */
    }

    return pclk;
}
#endif

/*----------------------------------------------------------
                    RTC INITIALIZATION
  ----------------------------------------------------------*/
void RTC_Init(void)
{
#if (USE_EXT_32KHZ == 0)
    u32 pclk;
    u32 preint_val;
    u32 prefrac_val;
#endif

    /* 1. Enable RTC peripheral power in PCONP (Bit 9) */
    PCONP |= PCRTC_BIT;

    /* 2. Disable and reset Clock Tick Counter */
    CCR = RTC_RESET;

    /* 3. Disable RTC interrupts and alarm masks */
    CIIR = 0x00;
    AMR  = 0xFF;

#if (USE_EXT_32KHZ == 1)
    /* Enable RTC using 32.768 kHz oscillator (CLKSRC = 1) */
    CCR = RTC_ENABLE | RTC_CLKSRC_32K;
#else
    /* Compute exact prescaler from actual runtime PCLK */
    pclk = RTC_GetActualPCLK();
    preint_val  = (pclk / 32768UL) - 1UL;
    prefrac_val = pclk - ((preint_val + 1UL) * 32768UL);

    PREINT  = preint_val;
    PREFRAC = prefrac_val;

    /* Clear RTC_RESET (bit 1) and set RTC_ENABLE (bit 0), CLKSRC = 0 */
    CCR = RTC_ENABLE;
#endif
}

/*----------------------------------------------------------
                    GET / SET RTC TIME, DATE, DAY
  ----------------------------------------------------------*/
void GetRTCTimeInfo(s32 *hour, s32 *minute, s32 *second)
{
    *hour   = HOUR;
    *minute = MIN;
    *second = SEC;
}

void SetRTCTimeInfo(u32 hour, u32 minute, u32 second)
{
    CCR &= ~RTC_ENABLE;
    HOUR = hour;
    MIN  = minute;
    SEC  = second;
    CCR |= RTC_ENABLE;
}

void GetRTCDateInfo(s32 *date, s32 *month, s32 *year)
{
    *date  = DOM;
    *month = MONTH;
    *year  = YEAR;
}

void SetRTCDateInfo(u32 date, u32 month, u32 year)
{
    CCR &= ~RTC_ENABLE;
    DOM   = date;
    MONTH = month;
    YEAR  = year;
    CCR |= RTC_ENABLE;
}

void GetRTCDay(s32 *day)
{
    *day = DOW;
}

void SetRTCDay(u32 day)
{
    CCR &= ~RTC_ENABLE;
    DOW = day;
    CCR |= RTC_ENABLE;
}
