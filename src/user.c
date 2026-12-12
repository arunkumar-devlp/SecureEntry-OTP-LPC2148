#include <LPC21xx.h>
#include "types.h"
#include "lcd.h"
#include "lcd_defines.h"
#include "kpm.h"
#include "spi_eeprom.h"
#include "kpm_defines.h"
#include "delay.h"
#include "user.h"
#include "otp.h"
#include "rtc.h"
#include "gsm.h"
#include "door.h"
#include "door_cgram.h"
#include <stdio.h>
#include <string.h>

extern volatile u8 edit_request;

// =========================================================
//                        USER DEFINES
// =========================================================

#define MAX_USERS                   4
#define USER_ID_LENGTH              4
#define PASSWORD_LENGTH             4
#define USER_SLOT_SIZE              0x10
#define USER_ID_OFFSET              0x00
#define USER_PASSWORD_OFFSET        0x04
#define USER_STATUS_OFFSET          0x08
#define USER_FAILED_COUNT_OFFSET    0x0C
#define USER_BLOCK_TIME_OFFSET      0x0D

#define EEPROM_INIT_ADDR            0x0040
#define INIT_MARKER                 0x3A
#define ADMIN_PASSWORD_ADDR         0x0050
#define DEFAULT_ADMIN_PASSWORD      0
#define ADMIN_INIT_ADDR             0x0054
#define ADMIN_INIT_MARKER           0x5B
#define MOBILE_INIT_ADDR            0x0055
#define MOBILE_INIT_MARKER          0x7D
#define MOBILE_BASE_ADDR            0x0060
#define MOBILE_MAX_LENGTH           10
#define MOBILE_SLOT_SIZE            (MOBILE_MAX_LENGTH + 1)

#define USER_ACTIVE                 1
#define USER_INACTIVE               0
#define USER_BLOCKED                2

#define MAX_PASSWORD_ATTEMPTS       3
#define PASSWORD_BLOCK_TIME         120

#define MAX_ADMIN_ATTEMPTS          3
#define ADMIN_LOCKOUT_SECONDS       60

#define mobile_1                    "xxxxxxxxxx"
#define mobile_2                    "xxxxxxxxxx"

#define OTP_INPUT_COMPLETE          1
#define OTP_INPUT_TIMEOUT           0
#define OTP_INPUT_ABORTED           2

#define PASSWORD_INPUT_COMPLETE     1
#define PASSWORD_INPUT_TIMEOUT      0
#define PASSWORD_INPUT_ABORTED      2

#define LOGIN_PASSWORD_TIMEOUT      30

#define NAV_MENU_STR                ((s8 *)"\x2A PREV   # NEXT")

// =========================================================
//                   ADMIN LOCKOUT STATE
// =========================================================

static u8  adminFailedAttempts = 0;
static u32 adminLockoutExpiry  = 0;

// =========================================================
//                   EEPROM ADDRESS FUNCTIONS
// =========================================================

static u16 UserIDAddress(u8 userNumber)
{
    return ((u16)(userNumber - 1) * USER_SLOT_SIZE) + USER_ID_OFFSET;
}

static u16 UserPasswordAddress(u8 userNumber)
{
    return ((u16)(userNumber - 1) * USER_SLOT_SIZE) + USER_PASSWORD_OFFSET;
}

static u16 UserMobileAddress(u8 userNumber)
{
    return MOBILE_BASE_ADDR + ((u16)(userNumber - 1) * MOBILE_SLOT_SIZE);
}

static u16 UserStatusAddress(u8 userNumber)
{
    return ((u16)(userNumber - 1) * USER_SLOT_SIZE) + USER_STATUS_OFFSET;
}

static u16 UserFailedCountAddress(u8 userNumber)
{
    return ((u16)(userNumber - 1) * USER_SLOT_SIZE) + USER_FAILED_COUNT_OFFSET;
}

static u16 UserBlockTimeAddress(u8 userNumber)
{
    return ((u16)(userNumber - 1) * USER_SLOT_SIZE) + USER_BLOCK_TIME_OFFSET;
}

// =========================================================
//                     USER STATUS & COUNTERS
// =========================================================

static u8 GetUserStatus(u8 userNumber)
{
    return (u8)ReadU32(UserStatusAddress(userNumber));
}

static void SetUserStatus(u8 userNumber, u8 status)
{
    StoreU32(UserStatusAddress(userNumber), status);
}

static u8 GetFailedCount(u8 userNumber)
{
    u8 count = ByteRead_25LC512(UserFailedCountAddress(userNumber));

    if(count > MAX_PASSWORD_ATTEMPTS)
    {
        count = 0;
        ByteWrite_25LC512(UserFailedCountAddress(userNumber), 0);
    }

    return count;
}

static void SetFailedCount(u8 userNumber, u8 count)
{
    ByteWrite_25LC512(UserFailedCountAddress(userNumber), count);
}

static u32 GetBlockExpiry(u8 userNumber)
{
    u16 addr = UserBlockTimeAddress(userNumber);
    u32 expiry;

    expiry  = (u32)ByteRead_25LC512(addr);
    expiry |= (u32)ByteRead_25LC512(addr + 1) << 8;
    expiry |= (u32)ByteRead_25LC512(addr + 2) << 16;

    return expiry;
}

static void SetBlockExpiry(u8 userNumber, u32 expiry)
{
    u16 addr = UserBlockTimeAddress(userNumber);

    ByteWrite_25LC512(addr,     (u8)(expiry & 0xFF));
    ByteWrite_25LC512(addr + 1, (u8)((expiry >> 8) & 0xFF));
    ByteWrite_25LC512(addr + 2, (u8)((expiry >> 16) & 0xFF));
}

static u32 GetBlockTime(u8 userNumber)
{
    u32 expiry = GetBlockExpiry(userNumber);
    u32 now, remaining;
    s32 hour, minute, second;

    if(expiry == 0)
        return 0;

    GetRTCTimeInfo(&hour, &minute, &second);
    now = ((u32)hour * 3600) + ((u32)minute * 60) + (u32)second;

    if(expiry > now)
        remaining = expiry - now;
    else if(expiry < now)
        remaining = (86400 - now) + expiry;
    else
        remaining = 0;

    if(remaining == 0 || remaining > PASSWORD_BLOCK_TIME)
    {
        SetBlockExpiry(userNumber, 0);
        SetFailedCount(userNumber, 0);
        if(GetUserStatus(userNumber) == USER_BLOCKED)
        {
            SetUserStatus(userNumber, USER_ACTIVE);
        }
        return 0;
    }

    return remaining;
}

static void SetBlockTime(u8 userNumber, u16 seconds)
{
    u32 now, expiry;
    s32 hour, minute, second;

    if(seconds == 0)
    {
        SetBlockExpiry(userNumber, 0);
        return;
    }

    GetRTCTimeInfo(&hour, &minute, &second);
    now = ((u32)hour * 3600) + ((u32)minute * 60) + (u32)second;

    expiry = now + seconds;
    if(expiry >= 86400)
        expiry -= 86400;

    SetBlockExpiry(userNumber, expiry);
}

// =========================================================
//                   EEPROM READ / WRITE HELPERS
// =========================================================

void StoreU32(u16 address, u32 data)
{
    u8 i;
    for(i = 0; i < 4; i++)
    {
        ByteWrite_25LC512(address + i, (u8)((data >> (8 * i)) & 0xFF));
    }
}

u32 ReadU32(u16 address)
{
    u32 data = 0;
    u8 i;
    for(i = 0; i < 4; i++)
    {
        data |= ((u32)ByteRead_25LC512(address + i) << (8 * i));
    }
    return data;
}

static void StoreUserMobile(u8 userNumber, s8 *mobile)
{
    u8 i;
    u16 address = UserMobileAddress(userNumber);

    for(i = 0; i < MOBILE_SLOT_SIZE; i++)
    {
        if(*(mobile + i) == '\0')
        {
            ByteWrite_25LC512(address + i, 0);
            break;
        }
        ByteWrite_25LC512(address + i, (u8)(*(mobile + i)));
    }

    for(i = i + 1; i < MOBILE_SLOT_SIZE; i++)
    {
        ByteWrite_25LC512(address + i, 0);
    }
}

static void ReadUserMobile(u8 userNumber, s8 *mobile)
{
    u8 i, data;
    u16 address = UserMobileAddress(userNumber);

    for(i = 0; i < MOBILE_MAX_LENGTH; i++)
    {
        data = ByteRead_25LC512(address + i);
        if(data == 0)
            break;
        *(mobile + i) = (s8)data;
    }

    *(mobile + i) = '\0';
}

void EEPROM_DisplayDiagnosticError(u8 status)
{
    CmdLCD(CLEAR_LCD);
    if(status == EEPROM_ERROR)
    {
        LCD_StringXY(0, 0, (s8 *)"EEPROM ERROR");
        LCD_StringXY(1, 0, (s8 *)"CHECK CONNECTION");
    }
    delay_s(3);
}

// =========================================================
//                      INITIALIZE USERS
// =========================================================

void InitializeUsers(void)
{
    u8 marker;
    u8 eeprom_status = EEPROM_Diagnose();

    if(eeprom_status != EEPROM_OK)
    {
        EEPROM_DisplayDiagnosticError(eeprom_status);
        return;
    }

    marker = ByteRead_25LC512(EEPROM_INIT_ADDR);

    if(marker != INIT_MARKER)
    {
        StoreU32(UserIDAddress(1), 1234);
        StoreU32(UserPasswordAddress(1), 1111);
        StoreUserMobile(1, (s8 *)mobile_1);
        SetUserStatus(1, USER_ACTIVE);
        SetFailedCount(1, 0);
        SetBlockTime(1, 0);

        StoreU32(UserIDAddress(2), 5678);
        StoreU32(UserPasswordAddress(2), 2222);
        StoreUserMobile(2, (s8 *)mobile_2);
        SetUserStatus(2, USER_ACTIVE);
        SetFailedCount(2, 0);
        SetBlockTime(2, 0);

        StoreU32(UserIDAddress(3), 0);
        StoreU32(UserPasswordAddress(3), 0);
        StoreUserMobile(3, (s8 *)"");
        SetUserStatus(3, USER_INACTIVE);
        SetFailedCount(3, 0);
        SetBlockTime(3, 0);

        StoreU32(UserIDAddress(4), 0);
        StoreU32(UserPasswordAddress(4), 0);
        StoreUserMobile(4, (s8 *)"");
        SetUserStatus(4, USER_INACTIVE);
        SetFailedCount(4, 0);
        SetBlockTime(4, 0);

        if(!ByteWrite_25LC512(EEPROM_INIT_ADDR, INIT_MARKER))
        {
            EEPROM_DisplayDiagnosticError(EEPROM_ERROR);
            return;
        }

        CmdLCD(CLEAR_LCD);
        LCD_StringXY(0, 0, (s8 *)"DEFAULT USERS");
        LCD_StringXY(1, 0, (s8 *)"INITIALIZED");
        delay_s(2);
    }

    if(ByteRead_25LC512(MOBILE_INIT_ADDR) != MOBILE_INIT_MARKER)
    {
        StoreUserMobile(1, (s8 *)mobile_1);
        StoreUserMobile(2, (s8 *)mobile_2);
        StoreUserMobile(3, (s8 *)"");
        StoreUserMobile(4, (s8 *)"");

        ByteWrite_25LC512(MOBILE_INIT_ADDR, MOBILE_INIT_MARKER);
    }

    if(ByteRead_25LC512(ADMIN_INIT_ADDR) != ADMIN_INIT_MARKER)
    {
        StoreU32(ADMIN_PASSWORD_ADDR, DEFAULT_ADMIN_PASSWORD);
        ByteWrite_25LC512(ADMIN_INIT_ADDR, ADMIN_INIT_MARKER);
    }
}

// =========================================================
//                  USER SEARCH & COMPACTION
// =========================================================

static u8 FindUserByID(u32 userID)
{
    u8 i, status;
    u32 storedID;

    if(userID == 0)
        return 0;

    for(i = 1; i <= MAX_USERS; i++)
    {
        status = GetUserStatus(i);
        if(status == USER_ACTIVE || status == USER_BLOCKED)
        {
            storedID = ReadU32(UserIDAddress(i));
            if(storedID == userID)
return i;
}
}
return 0;
}
static u8 FindEmptyUserSlot(void)
{
u8 i;
for(i = 1; i <= MAX_USERS; i++)
{
if(GetUserStatus(i) == USER_INACTIVE)
return i;
}
return 0;
}
static u8 CountRegisteredUsers(void)
{
u8 i, status, count = 0;
for(i = 1; i <= MAX_USERS; i++)
{
status = GetUserStatus(i);
if(status == USER_ACTIVE || status == USER_BLOCKED)
{
count++;
}
}
return count;
}
static void CompactUsers(void)
{
u8 i, j, status, failedCount;
u32 id, password, blockTime;
s8 mobile[MOBILE_SLOT_SIZE];
for(i = 1; i <= MAX_USERS; i++)
{
if(GetUserStatus(i) == USER_INACTIVE)
{
for(j = i + 1; j <= MAX_USERS; j++)
{
status = GetUserStatus(j);
if(status == USER_ACTIVE || status == USER_BLOCKED)
{
id = ReadU32(UserIDAddress(j));
password = ReadU32(UserPasswordAddress(j));
failedCount = GetFailedCount(j);
blockTime = GetBlockTime(j);
ReadUserMobile(j, mobile);
StoreU32(UserIDAddress(i), id);
StoreU32(UserPasswordAddress(i), password);
StoreUserMobile(i, mobile);
SetUserStatus(i, status);
SetFailedCount(i, failedCount);
SetBlockTime(i, (blockTime > 0) ? (u16)blockTime : 0);
StoreU32(UserIDAddress(j), 0);
StoreU32(UserPasswordAddress(j), 0);
StoreUserMobile(j, (s8 *)"");
SetUserStatus(j, USER_INACTIVE);
SetFailedCount(j, 0);
SetBlockTime(j, 0);
break;
}
}
}
}
}
/* Test Case 5: Detailed Lockout Reason & Remaining Countdown Display */
static void ShowUserBlockedDetails(u8 userNumber, u32 remainingSec)
{
s8 buf[17];
u32 mins, secs;
CmdLCD(CLEAR_LCD);
if(remainingSec > 0)
{
mins = remainingSec / 60;
secs = remainingSec % 60;
sprintf((char *)buf, "WAIT: %02lu:%02lu", (unsigned long)mins, (unsigned long)secs);
LCD_StringXY(0, 0, (s8 *)"USER BLOCKED");
LCD_StringXY(1, 0, buf);
}
else if(GetUserStatus(userNumber) == USER_BLOCKED)
{
LCD_StringXY(0, 0, (s8 *)"BLOCKED BY SMS");
LCD_StringXY(1, 0, (s8 *)"SEND UNBLOCK");
}
else
{
LCD_StringXY(0, 0, (s8 *)"USER BLOCKED");
LCD_StringXY(1, 0, (s8 *)"ACCESS DENIED");
}
delay_s(3);
CmdLCD(CLEAR_LCD);
}
// =========================================================
//                    MOBILE NUMBER HELPERS
// =========================================================
static u8 IsValidMobileNumber(s8 *mobile)
{
u8 i, allSame;
s8 firstDigit;
for(i = 0; i < 10; i++)
{
if(*(mobile + i) < '0' || *(mobile + i) > '9')
return 0;
}
if(*(mobile + 10) != '\0')
return 0;
firstDigit = *(mobile + 0);
if(firstDigit != '6' &&
firstDigit != '7' &&
firstDigit != '8' &&
firstDigit != '9')
{
return 0;
}
allSame = 1;
for(i = 1; i < 10; i++)
{
if(*(mobile + i) != *(mobile + 0))
{
allSame = 0;
break;
}
}
if(allSame)
return 0;
return 1;
}
static void MakeGSMNumber(s8 *mobile10, s8 *gsmNumber)
{
u8 i;
*(gsmNumber + 0) = '+';
*(gsmNumber + 1) = '9';
*(gsmNumber + 2) = '1';
for(i = 0; i < 10; i++)
{
*(gsmNumber + i + 3) = *(mobile10 + i);
}
*(gsmNumber + 13) = '\0';
}
static u8 IsRegisteredSender(s8 *sender, u32 userID)
{
u8 userNumber;
s8 registeredMobile[MOBILE_SLOT_SIZE];
s8 gsmMobile[16];
userNumber = FindUserByID(userID);
if(userNumber == 0)
return 0;
ReadUserMobile(userNumber, registeredMobile);
if(IsValidMobileNumber(registeredMobile) == 0)
return 0;
MakeGSMNumber(registeredMobile, gsmMobile);
if(strcmp((char *)sender, (char *)gsmMobile) == 0)
return 1;
return 0;
}
// =========================================================
//              BACKGROUND SMS COMMAND HANDLER
// =========================================================
u8 ProcessBackgroundSMS(u32 activeUserID)
{
s8 sender[32];
s8 message[120];
s8 mobile[MOBILE_SLOT_SIZE];
s8 gsmMobile[16];
s8 reply[180];
u32 smsUserID = 0;
u8 result, targetUser;
result = GSM_ReadSMS(
sender,
sizeof(sender),
message,
sizeof(message),
&smsUserID
);
if(result == GSM_SMS_BLOCK)
{
targetUser = FindUserByID(smsUserID);
if(targetUser != 0 && IsRegisteredSender(sender, smsUserID))
{
SetUserStatus(targetUser, USER_BLOCKED);
SetFailedCount(targetUser, MAX_PASSWORD_ATTEMPTS);
SetBlockTime(targetUser, 0);
if(activeUserID == smsUserID)
{
OTP_Cancel();
}
ReadUserMobile(targetUser, mobile);
MakeGSMNumber(mobile, gsmMobile);
sprintf((char *)reply,
"SecureEntry: %lu is BLOCKED. Any pending OTP is cancelled. Reply UNBLOCK %lu to restore access.",
(unsigned long)smsUserID,
(unsigned long)smsUserID);
GSM_SendSMS(gsmMobile, reply);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER BLOCKED");
LCD_StringXY(1, 0, (s8 *)"VIA SMS CMD");
delay_s(2);
if(activeUserID == smsUserID)
return 1;
}
}
else if(result == GSM_SMS_UNBLOCK)
{
targetUser = FindUserByID(smsUserID);
if(targetUser != 0 && IsRegisteredSender(sender, smsUserID))
{
SetUserStatus(targetUser, USER_ACTIVE);
SetFailedCount(targetUser, 0);
SetBlockTime(targetUser, 0);
ReadUserMobile(targetUser, mobile);
MakeGSMNumber(mobile, gsmMobile);
sprintf((char *)reply,
"SecureEntry: %lu is ACTIVE. Enter your user ID at the door to request a new OTP.",
(unsigned long)smsUserID);
GSM_SendSMS(gsmMobile, reply);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER UNBLOCKED");
LCD_StringXY(1, 0, (s8 *)"VIA SMS CMD");
delay_s(2);
}
}
return 0;
}
// =========================================================
//                       SEND OTP SMS
// =========================================================
static u8 SendOTPMessage(u32 userID, u32 otp)
{
u8 userNumber, gsm_status;
s8 mobile[MOBILE_SLOT_SIZE];
s8 gsmMobile[16];
s8 message[256];
s32 hour, minute, seconds, date, month, year;
userNumber = FindUserByID(userID);
if(userNumber == 0)
return 0;
ReadUserMobile(userNumber, mobile);
if(IsValidMobileNumber(mobile) == 0)
return 0;
MakeGSMNumber(mobile, gsmMobile);
GetRTCTimeInfo(&hour, &minute, &seconds);
GetRTCDateInfo(&date, &month, &year);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"SMS NUMBER:");
LCD_StringXY(1, 0, gsmMobile);
delay_s(2);
sprintf(
(char *)message,
"SecureEntry: Access requested for %lu at %02lu:%02lu:%02lu (%02lu-%02lu-%04lu). OTP: %06lu. Valid for 60 seconds. If this was not you, reply BLOCK %lu.",
(unsigned long)userID,
(unsigned long)hour,
(unsigned long)minute,
(unsigned long)seconds,
(unsigned long)date,
(unsigned long)month,
(unsigned long)year,
(unsigned long)otp,
(unsigned long)userID
);
gsm_status = GSM_Diagnose();
if(gsm_status != GSM_DIAG_OK)
{
GSM_DisplayDiagnosticError(gsm_status);
return 0;
}
if(GSM_SendSMS(gsmMobile, message))
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"OTP SENT");
LCD_StringXY(1, 0, (s8 *)"CHECK MOBILE");
delay_s(2);
return 1;
}
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"SMS FAILED");
LCD_StringXY(1, 0, (s8 *)"TRY AGAIN");
delay_s(2);
return 0;
}
// =========================================================
//                   KEYPAD INPUT ROUTINES
// =========================================================
static u8 ReadOTPWithTimeout(u32 currentUserID, u32 *enteredOTP)
{
u32 num = 0, key, remainingSeconds, lastDisplayedSecond = 999;
u8 digits = 0, pos = 0;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"OTP TIME: ");
LCD_StringXY(1, 0, (s8 *)"OTP:");
while(1)
{
if(edit_request)
return OTP_INPUT_ABORTED;
/* Test Case 2: Abort immediately if SMS BLOCK arrives while typing OTP */
if(ProcessBackgroundSMS(currentUserID))
return OTP_INPUT_ABORTED;
remainingSeconds = OTP_GetRemainingSeconds();
if(remainingSeconds == 0)
return OTP_INPUT_TIMEOUT;
if(remainingSeconds != lastDisplayedSecond)
{
lastDisplayedSecond = remainingSeconds;
LCD_GotoXY(0, 9);
CharLCD((u8)((remainingSeconds / 10) + '0'));
CharLCD((u8)((remainingSeconds % 10) + '0'));
CharLCD(' ');
CharLCD(' ');
}
key = keyscan_nb();
if(key == 0)
continue;
if(key >= '0' && key <= '9')
{
if(digits < 6)
{
num = (num * 10) + (key - '0');
LCD_CharXY(1, digits + 4, (u8)key);
pos++;
digits++;
}
}
else if(key == KEY_BACKSPACE && digits > 0)
{
num /= 10;
digits--;
pos--;
LCD_CharXY(1, pos + 4, ' ');
LCD_GotoXY(1, pos + 4);
}
else if(key == KEY_CLEAR)
{
num = 0;
digits = 0;
pos = 0;
LCD_StringXY(1, 4, (s8 *)"      ");
LCD_GotoXY(1, 4);
}
else if(key == KEY_ENTER && digits == 6)
{
*enteredOTP = num;
return OTP_INPUT_COMPLETE;
}
}
}
static u8 ReadMobileNumber(s8 *mobile, u8 row, u8 col)
{
u8 pos = 0, i;
u32 key;
for(i = 0; i < MOBILE_SLOT_SIZE; i++)
*(mobile + i) = '\0';
LCD_GotoXY(row, col);
while(1)
{
if(edit_request)
return 0;
key = keyscan_nb();
if(key == 0)
{
delay_ms(20);
continue;
}
if(key >= '0' && key <= '9')
{
if(pos < 10)
{
*(mobile + pos) = (s8)key;
pos++;
*(mobile + pos) = '\0';
LCD_CharXY(row, col + pos - 1, (u8)key);
}
else
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ENTER 10 DIGITS");
LCD_StringXY(1, 0, (s8 *)"ONLY");
delay_s(2);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"MOBILE NUMBER");
for(i = 0; i < MOBILE_SLOT_SIZE; i++)
*(mobile + i) = '\0';
pos = 0;
LCD_GotoXY(row, col);
}
}
else if(key == KEY_BACKSPACE && pos > 0)
{
pos--;
*(mobile + pos) = '\0';
LCD_CharXY(row, col + pos, ' ');
LCD_GotoXY(row, col + pos);
}
else if(key == KEY_CLEAR)
{
for(i = 0; i < MOBILE_SLOT_SIZE; i++)
*(mobile + i) = '\0';
pos = 0;
for(i = 0; i < 10; i++)
LCD_CharXY(row, col + i, ' ');
LCD_GotoXY(row, col);
}
else if(key == KEY_ENTER)
{
if(pos == 10)
return 1;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ENTER 10 DIGITS");
LCD_StringXY(1, 0, (s8 *)"MOBILE NUMBER");
delay_s(2);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"MOBILE NUMBER");
pos = 0;
for(i = 0; i < MOBILE_SLOT_SIZE; i++)
*(mobile + i) = '\0';
LCD_GotoXY(row, col);
}
}
}
static u8 ReadPasswordWithTimeout(u32 *enteredPassword)
{
u32 num = 0, key, startTotalSeconds, currentTotalSeconds, elapsed, remainingSeconds;
u8 digits = 0, lastDisplayedSecond = 255;
s32 hour, minute, second;
GetRTCTimeInfo(&hour, &minute, &second);
startTotalSeconds = ((u32)hour * 3600) + ((u32)minute * 60) + (u32)second;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"PASS TIME:30s");
LCD_StringXY(1, 0, (s8 *)"PASS:");
while(1)
{
if(edit_request)
return PASSWORD_INPUT_ABORTED;
GetRTCTimeInfo(&hour, &minute, &second);
currentTotalSeconds = ((u32)hour * 3600) + ((u32)minute * 60) + (u32)second;
if(currentTotalSeconds >= startTotalSeconds)
elapsed = currentTotalSeconds - startTotalSeconds;
else
elapsed = (86400 - startTotalSeconds) + currentTotalSeconds;
if(elapsed >= LOGIN_PASSWORD_TIMEOUT)
return PASSWORD_INPUT_TIMEOUT;
remainingSeconds = LOGIN_PASSWORD_TIMEOUT - elapsed;
if(remainingSeconds != lastDisplayedSecond)
{
lastDisplayedSecond = (u8)remainingSeconds;
LCD_GotoXY(0, 10);
CharLCD((u8)((remainingSeconds / 10) + '0'));
CharLCD((u8)((remainingSeconds % 10) + '0'));
CharLCD('s');
}
key = keyscan_nb();
if(key == 0)
{
delay_ms(20);
continue;
}
if(key >= '0' && key <= '9' && digits < PASSWORD_LENGTH)
{
num = (num * 10) + (key - '0');
LCD_CharXY(1, digits + 5, '*');
digits++;
}
else if(key == KEY_BACKSPACE && digits > 0)
{
digits--;
num /= 10;
LCD_CharXY(1, digits + 5, ' ');
LCD_GotoXY(1, digits + 5);
}
else if(key == KEY_CLEAR)
{
num = 0;
digits = 0;
LCD_StringXY(1, 5, (s8 *)"    ");
LCD_GotoXY(1, 5);
}
else if(key == KEY_ENTER)
{
if(digits != PASSWORD_LENGTH)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ENTER 4 CHAR");
LCD_StringXY(1, 0, (s8 *)"ONLY");
delay_s(1);
num = 0;
digits = 0;
lastDisplayedSecond = 255;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"PASS TIME:30s");
LCD_StringXY(1, 0, (s8 *)"PASS:");
continue;
}
*enteredPassword = num;
return PASSWORD_INPUT_COMPLETE;
}
}
}
static u32 ReadUserID(u8 row, u8 start_pos, s8 *line1, s8 *line2)
{
u32 num, key;
u8 digits, pos, i;
while(1)
{
num = 0;
digits = 0;
pos = start_pos;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, line1);
LCD_StringXY(1, 0, line2);
LCD_GotoXY(row, start_pos);
while(1)
{
if(edit_request)
return 0;
key = keyscan_nb();
if(key == 0)
{
delay_ms(20);
continue;
}
if(key >= '0' && key <= '9' && digits < USER_ID_LENGTH)
{
num = (num * 10) + (key - '0');
if(pos < 16)
LCD_CharXY(row, pos, (u8)key);
pos++;
digits++;
}
else if(key == KEY_BACKSPACE && digits > 0)
{
digits--;
num /= 10;
pos--;
LCD_CharXY(row, pos, ' ');
LCD_GotoXY(row, pos);
}
else if(key == KEY_CLEAR)
{
num = 0;
digits = 0;
pos = start_pos;
for(i = start_pos; i < 16; i++)
LCD_CharXY(row, i, ' ');
LCD_GotoXY(row, start_pos);
}
else if(key == KEY_ENTER)
{
if(digits != USER_ID_LENGTH)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ENTER 4");
LCD_StringXY(1, 0, (s8 *)"CHARACTERS ONLY");
delay_s(2);
break;
}
return num;
}
}
}
}
static u32 ReadUserPassword(u8 row, u8 start_pos, s8 *line1, s8 *line2)
{
u32 num, key;
u8 digits, pos, i;
while(1)
{
num = 0;
digits = 0;
pos = start_pos;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, line1);
LCD_StringXY(1, 0, line2);
LCD_GotoXY(row, start_pos);
while(1)
{
if(edit_request)
return 0;
key = keyscan_nb();
if(key == 0)
{
delay_ms(20);
continue;
}
if(key >= '0' && key <= '9' && digits < PASSWORD_LENGTH)
{
num = (num * 10) + (key - '0');
if(pos < 16)
LCD_CharXY(row, pos, '*');
pos++;
digits++;
}
else if(key == KEY_BACKSPACE && digits > 0)
{
digits--;
num /= 10;
pos--;
LCD_CharXY(row, pos, ' ');
LCD_GotoXY(row, pos);
}
else if(key == KEY_CLEAR)
{
num = 0;
digits = 0;
pos = start_pos;
for(i = start_pos; i < 16; i++)
LCD_CharXY(row, i, ' ');
LCD_GotoXY(row, start_pos);
}
else if(key == KEY_ENTER)
{
if(digits != PASSWORD_LENGTH)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ENTER 4 CHAR");
LCD_StringXY(1, 0, (s8 *)"ONLY");
delay_s(2);
break;
}
return num;
}
}
}
}
// =========================================================
//                      NORMAL USER LOGIN
// =========================================================
void Login(void)
{
u32 enteredID, enteredPassword, storedPassword, otp, enteredOTP, remBlock;
u8 userNumber, smsResult, otpInputResult;
u8 passwordFailedAttempts, attemptsLeft, passwordInputResult;
enteredID = ReadUserID(1, 3, (s8 *)"ENTER USER ID", (s8 *)"ID:");
if(EEPROM_Diagnose() == EEPROM_ERROR)
{
EEPROM_DisplayDiagnosticError(EEPROM_ERROR);
return;
}
if(edit_request)
return;
ProcessBackgroundSMS(0);
userNumber = FindUserByID(enteredID);
if(userNumber == 0)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER NOT FOUND");
delay_s(2);
return;
}
/* Test Case 5: Check lockout timer & display exact reason/countdown */
remBlock = GetBlockTime(userNumber);
if(remBlock > 0 || GetUserStatus(userNumber) == USER_BLOCKED)
{
ShowUserBlockedDetails(userNumber, remBlock);
return;
}
storedPassword = ReadU32(UserPasswordAddress(userNumber));
passwordFailedAttempts = GetFailedCount(userNumber);
while(passwordFailedAttempts < MAX_PASSWORD_ATTEMPTS)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER ");
CharLCD(userNumber + '0');
LCD_StringXY(1, 0, (s8 *)"ENTER PASSWORD");
delay_ms(500);
passwordInputResult = ReadPasswordWithTimeout(&enteredPassword);
if(passwordInputResult == PASSWORD_INPUT_ABORTED)
return;
if(passwordInputResult == PASSWORD_INPUT_TIMEOUT)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"PASSWORD TIMEOUT");
LCD_StringXY(1, 0, (s8 *)"LOGIN AGAIN");
delay_s(2);
return;
}
if(enteredPassword == storedPassword)
{
SetFailedCount(userNumber, 0);
SetBlockTime(userNumber, 0);
SetUserStatus(userNumber, USER_ACTIVE);
break;
}
passwordFailedAttempts++;
SetFailedCount(userNumber, passwordFailedAttempts);
if(passwordFailedAttempts >= MAX_PASSWORD_ATTEMPTS)
{
SetUserStatus(userNumber, USER_BLOCKED);
SetBlockTime(userNumber, PASSWORD_BLOCK_TIME);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER BLOCKED");
LCD_StringXY(1, 0, (s8 *)"WAIT: 02:00");
delay_s(3);
return;
}
attemptsLeft = MAX_PASSWORD_ATTEMPTS - passwordFailedAttempts;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"WRONG PASSWORD");
LCD_StringXY(1, 0, (s8 *)"LEFT: ");
CharLCD(attemptsLeft + '0');
delay_s(2);
}
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"LOGIN SUCCESS");
LCD_StringXY(1, 0, (s8 *)"GENERATING OTP");
delay_s(1);
otp = OTP_Generate();
smsResult = SendOTPMessage(enteredID, otp);
if(smsResult == 0)
{
OTP_Cancel();
return;
}
otpInputResult = ReadOTPWithTimeout(enteredID, &enteredOTP);
if(otpInputResult == OTP_INPUT_ABORTED)
return;
if(otpInputResult == OTP_INPUT_TIMEOUT)
{
OTP_Cancel();
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"OTP EXPIRED");
LCD_StringXY(1, 0, (s8 *)"ACCESS DENIED");
delay_s(2);
return;
}
if(!OTP_Verify(enteredOTP))
{
OTP_Cancel();
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"WRONG OTP");
LCD_StringXY(1, 0, (s8 *)"ACCESS DENIED");
delay_s(2);
return;
}
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"OTP VERIFIED");
LCD_StringXY(1, 0, (s8 *)"PROCESSING...");
delay_s(1);
/* Test Case 2: Final check for incoming SMS BLOCK right before opening door */
ProcessBackgroundSMS(enteredID);
if(GetUserStatus(userNumber) == USER_BLOCKED)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ACCESS DENIED");
LCD_StringXY(1, 0, (s8 *)"DOOR LOCKED");
delay_s(2);
}
else
{
CmdLCD(CLEAR_LCD);
StrLCD((s8 *)"ACCESS GRANTED");
CmdLCD(0xC0);
StrLCD((s8 *)"FOR USER ");
U32LCD(enteredID);
delay_ms(1000);
/* Test Case 1: Full 4-stage Door Opening -> Opened -> Closing -> Closed sequence */
Door_AccessSequence();
}
}
// =========================================================
//                 ADMIN & USER MANAGEMENT
// =========================================================
/* Test Case 6: Admin Password Brute-Force Lockout */
static u8 AuthenticateAdmin(void)
{
u32 enteredPassword, storedAdminPassword, now, remaining;
s32 hour, minute, second;
s8 buf[17];
GetRTCTimeInfo(&hour, &minute, &second);
now = ((u32)hour * 3600) + ((u32)minute * 60) + (u32)second;
if(adminLockoutExpiry != 0)
{
if(adminLockoutExpiry > now)
remaining = adminLockoutExpiry - now;
else if(adminLockoutExpiry < now)
remaining = (86400 - now) + adminLockoutExpiry;
else
remaining = 0;
if(remaining > 0 && remaining <= ADMIN_LOCKOUT_SECONDS)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ADMIN LOCKED");
sprintf((char *)buf, "WAIT: %02lu SEC", (unsigned long)remaining);
LCD_StringXY(1, 0, buf);
delay_s(2);
return 0;
}
else
{
adminLockoutExpiry  = 0;
adminFailedAttempts = 0;
}
}
enteredPassword = ReadUserPassword(1, 9, (s8 *)"ADMIN ACCESS", (s8 *)"PASSWORD:");
if(edit_request)
return 0;
storedAdminPassword = ReadU32(ADMIN_PASSWORD_ADDR);
if(enteredPassword == storedAdminPassword)
{
adminFailedAttempts = 0;
adminLockoutExpiry  = 0;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ADMIN");
LCD_StringXY(1, 0, (s8 *)"AUTHENTICATED");
delay_s(1);
return 1;
}
adminFailedAttempts++;
if(adminFailedAttempts >= MAX_ADMIN_ATTEMPTS)
{
GetRTCTimeInfo(&hour, &minute, &second);
now = ((u32)hour * 3600) + ((u32)minute * 60) + (u32)second;
adminLockoutExpiry = now + ADMIN_LOCKOUT_SECONDS;
if(adminLockoutExpiry >= 86400)
adminLockoutExpiry -= 86400;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ADMIN LOCKED");
LCD_StringXY(1, 0, (s8 *)"WAIT: 60 SEC");
delay_s(2);
}
else
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"WRONG PASSWORD");
LCD_StringXY(1, 0, (s8 *)"LEFT: ");
CharLCD((u8)((MAX_ADMIN_ATTEMPTS - adminFailedAttempts) + '0'));
delay_s(2);
}
return 0;
}
static void AddUser(void)
{
u8 userNumber;
u32 newID, newPassword, confirmPassword;
s8 newMobile[MOBILE_SLOT_SIZE];
userNumber = FindEmptyUserSlot();
if(userNumber == 0)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER MEMORY FULL");
delay_s(2);
return;
}
newID = ReadUserID(1, 3, (s8 *)"ADD USER", (s8 *)"ID:");
if(edit_request)
return;
/* Test Case 3: Reject ID 0000 and duplicate User IDs */
if(newID == 0)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"INVALID ID");
LCD_StringXY(1, 0, (s8 *)"CANNOT BE 0000");
delay_s(2);
return;
}
if(FindUserByID(newID) != 0)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ID ALREADY EXISTS");
LCD_StringXY(1, 0, (s8 *)"TRY AGAIN");
delay_s(2);
return;
}
while(1)
{
newPassword = ReadUserPassword(1, 5, (s8 *)"ADD PASSWORD", (s8 *)"PASS:");
if(edit_request)
return;
confirmPassword = ReadUserPassword(1, 5, (s8 *)"CONFIRM PASSWORD", (s8 *)"PASS:");
if(edit_request)
return;
if(newPassword == confirmPassword)
break;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"PASSWORD");
LCD_StringXY(1, 0, (s8 *)"MISMATCH");
delay_s(2);
}
while(1)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"MOBILE NUMBER");
if(ReadMobileNumber(newMobile, 1, 0) == 0)
return;
if(edit_request)
return;
if(IsValidMobileNumber(newMobile))
break;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"MOBILE NUMBER");
LCD_StringXY(1, 0, (s8 *)"IS INVALID");
delay_s(2);
}
StoreU32(UserIDAddress(userNumber), newID);
StoreU32(UserPasswordAddress(userNumber), newPassword);
StoreUserMobile(userNumber, newMobile);
SetUserStatus(userNumber, USER_ACTIVE);
SetFailedCount(userNumber, 0);
SetBlockTime(userNumber, 0);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER ");
CharLCD(userNumber + '0');
LCD_StringXY(0, 7, (s8 *)"ADDED");
LCD_StringXY(1, 0, (s8 *)"SUCCESSFULLY");
delay_s(2);
}
static void ModifyUser(void)
{
u32 targetID, enteredPassword, storedPassword, newID, newPassword, confirmPassword, remBlock;
u8 targetUser;
u32 key;
s8 newMobile[MOBILE_SLOT_SIZE];
targetID = ReadUserID(1, 3, (s8 *)"MODIFY USER", (s8 *)"ID:");
if(edit_request)
return;
targetUser = FindUserByID(targetID);
if(targetUser == 0)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER NOT FOUND");
delay_s(2);
return;
}
remBlock = GetBlockTime(targetUser);
if(remBlock > 0 || GetUserStatus(targetUser) == USER_BLOCKED)
{
ShowUserBlockedDetails(targetUser, remBlock);
return;
}
enteredPassword = ReadUserPassword(1, 5, (s8 *)"ENTER PASSWORD", (s8 *)"PASS:");
if(edit_request)
return;
storedPassword = ReadU32(UserPasswordAddress(targetUser));
if(enteredPassword != storedPassword)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"WRONG PASSWORD");
LCD_StringXY(1, 0, (s8 *)"ACCESS DENIED");
delay_s(2);
return;
}
while(1)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"1.ID 2.PASS");
LCD_StringXY(1, 0, (s8 *)"3.MOBILE 4.BACK");
while(1)
{
if(edit_request)
return;
key = keyscan_nb();
if(key == '1' || key == '2' || key == '3' || key == '4')
break;
delay_ms(20);
}
if(key == '1')
{
newID = ReadUserID(1, 3, (s8 *)"NEW USER ID", (s8 *)"ID:");
if(edit_request)
return;
/* Test Case 3: Reject ID 0000 and duplicate IDs */
if(newID == 0)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"INVALID ID");
delay_s(2);
continue;
}
if(FindUserByID(newID) != 0 && FindUserByID(newID) != targetUser)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ID ALREADY EXISTS");
delay_s(2);
continue;
}
StoreU32(UserIDAddress(targetUser), newID);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER ");
CharLCD(targetUser + '0');
LCD_StringXY(1, 0, (s8 *)"ID UPDATED");
delay_s(2);
}
else if(key == '2')
{
while(1)
{
newPassword = ReadUserPassword(1, 5, (s8 *)"NEW PASSWORD", (s8 *)"PASS:");
if(edit_request)
return;
confirmPassword = ReadUserPassword(1, 5, (s8 *)"CONFIRM PASSWORD", (s8 *)"PASS:");
if(edit_request)
return;
if(newPassword == confirmPassword)
break;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"PASSWORD");
LCD_StringXY(1, 0, (s8 *)"MISMATCH");
delay_s(2);
}
StoreU32(UserPasswordAddress(targetUser), newPassword);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER ");
CharLCD(targetUser + '0');
LCD_StringXY(1, 0, (s8 *)"PASS UPDATED");
delay_s(2);
}
else if(key == '3')
{
while(1)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"NEW MOBILE");
if(ReadMobileNumber(newMobile, 1, 0) == 0)
return;
if(edit_request)
return;
if(IsValidMobileNumber(newMobile))
break;
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"MOBILE NUMBER");
LCD_StringXY(1, 0, (s8 *)"IS INVALID");
delay_s(2);
}
StoreUserMobile(targetUser, newMobile);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER ");
CharLCD(targetUser + '0');
LCD_StringXY(0, 7, (s8 *)"MOBILE");
LCD_StringXY(1, 0, (s8 *)"NUMBER UPDATED");
delay_s(2);
}
else if(key == '4')
{
return;
}
}
}
static void DeleteSelectedUser(void)
{
u32 targetID, key;
u8 targetUser;
/* Test Case 4: Prevent deleting the last remaining user */
if(CountRegisteredUsers() <= 1)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"CANNOT DELETE");
LCD_StringXY(1, 0, (s8 *)"LAST USER");
delay_s(2);
return;
}
targetID = ReadUserID(1, 3, (s8 *)"DELETE USER", (s8 *)"ID:");
if(edit_request)
return;
targetUser = FindUserByID(targetID);
if(targetUser == 0)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER NOT FOUND");
LCD_StringXY(1, 0, (s8 *)"TRY AGAIN");
delay_s(2);
return;
}
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"DELETE USER?");
LCD_StringXY(1, 0, (s8 *)"1:YES  2:NO");
while(1)
{
if(edit_request)
return;
key = keyscan_nb();
if(key == '1' || key == '2')
break;
delay_ms(20);
}
if(key == '2')
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"DELETE CANCELLED");
delay_s(2);
return;
}
StoreU32(UserIDAddress(targetUser), 0);
StoreU32(UserPasswordAddress(targetUser), 0);
StoreUserMobile(targetUser, (s8 *)"");
SetUserStatus(targetUser, USER_INACTIVE);
SetFailedCount(targetUser, 0);
SetBlockTime(targetUser, 0);
CompactUsers();
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER ");
CharLCD(targetUser + '0');
LCD_StringXY(0, 7, (s8 *)"DELETED");
LCD_StringXY(1, 0, (s8 *)"SUCCESSFULLY");
delay_s(2);
}
static void BlockUnblockUser(void)
{
u32 targetID, key;
u8 targetUser;
targetID = ReadUserID(1, 3, (s8 *)"BLOCK/UNBLOCK", (s8 *)"ID:");
if(edit_request)
return;
targetUser = FindUserByID(targetID);
if(targetUser == 0)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER NOT FOUND");
LCD_StringXY(1, 0, (s8 *)"TRY AGAIN");
delay_s(2);
return;
}
if(GetBlockTime(targetUser) == 0 && GetUserStatus(targetUser) != USER_BLOCKED)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER NOT BLOCKED");
LCD_StringXY(1, 0, (s8 *)"1:BLOCK 2:BACK");
while(1)
{
if(edit_request)
return;
key = keyscan_nb();
if(key == '1' || key == '2')
break;
delay_ms(20);
}
if(key == '2')
return;
SetUserStatus(targetUser, USER_BLOCKED);
SetFailedCount(targetUser, MAX_PASSWORD_ATTEMPTS);
SetBlockTime(targetUser, 0);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER ");
CharLCD(targetUser + '0');
LCD_StringXY(1, 0, (s8 *)"BLOCKED");
delay_s(2);
return;
}
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER BLOCKED");
LCD_StringXY(1, 0, (s8 *)"1:UNBLOCK 2:BACK");
while(1)
{
if(edit_request)
return;
key = keyscan_nb();
if(key == '1' || key == '2')
break;
delay_ms(20);
}
if(key == '2')
return;
SetUserStatus(targetUser, USER_ACTIVE);
SetFailedCount(targetUser, 0);
SetBlockTime(targetUser, 0);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"USER ");
CharLCD(targetUser + '0');
LCD_StringXY(0, 7, (s8 *)"UNBLOCKED");
LCD_StringXY(1, 0, (s8 *)"LOGIN AVAILABLE");
delay_s(2);
}
static void ChangeAdminPassword(void)
{
u32 oldPassword, newPassword, confirmPassword, storedPassword;
oldPassword = ReadUserPassword(1, 8, (s8 *)"CHANGE ADMIN", (s8 *)"OLDPASS:");
if(edit_request)
return;
storedPassword = ReadU32(ADMIN_PASSWORD_ADDR);
if(oldPassword != storedPassword)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"WRONG PASSWORD");
LCD_StringXY(1, 0, (s8 *)"ACCESS DENIED");
delay_s(2);
return;
}
newPassword = ReadUserPassword(1, 5, (s8 *)"NEW ADMIN PASS", (s8 *)"PASS:");
if(edit_request)
return;
confirmPassword = ReadUserPassword(1, 5, (s8 *)"CONFIRM PASSWORD", (s8 *)"PASS:");
if(edit_request)
return;
if(newPassword != confirmPassword)
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"PASSWORD");
LCD_StringXY(1, 0, (s8 *)"MISMATCH");
delay_s(2);
return;
}
StoreU32(ADMIN_PASSWORD_ADDR, newPassword);
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"ADMIN PASSWORD");
LCD_StringXY(1, 0, (s8 *)"UPDATED");
delay_s(2);
}
static void ViewUsers(void)
{
u8 activeUsers[MAX_USERS];
u8 userCount, remaining, i, j, status;
u32 key, userID;
u16 menuTime;
s8 buffer[17];
while(1)
{
userCount = 0;
for(i = 1; i <= MAX_USERS; i++)
{
status = GetUserStatus(i);
if(status == USER_ACTIVE || status == USER_BLOCKED)
{
activeUsers[userCount++] = i;
}
}
remaining = MAX_USERS - userCount;
j = 0;
while(j < userCount)
{
CmdLCD(CLEAR_LCD);
i = activeUsers[j];
userID = ReadU32(UserIDAddress(i));
sprintf((char *)buffer, "USER %d - ID:%lu", i, (unsigned long)userID);
LCD_StringXY(0, 0, buffer);
if((j + 1) < userCount)
{
i = activeUsers[j + 1];
userID = ReadU32(UserIDAddress(i));
sprintf((char *)buffer, "USER %d - ID:%lu", i, (unsigned long)userID);
LCD_StringXY(1, 0, buffer);
}
menuTime = 0;
while(menuTime < 3000)
{
if(edit_request)
return;
key = keyscan_nb();
if(key == '1')
return;
delay_ms(20);
menuTime += 20;
}
j += 2;
}
CmdLCD(CLEAR_LCD);
sprintf((char *)buffer, "TOTAL USERS:%d", MAX_USERS);
LCD_StringXY(0, 0, buffer);
sprintf((char *)buffer, "ADDED:%d REM:%d", userCount, remaining);
LCD_StringXY(1, 0, buffer);
menuTime = 0;
while(menuTime < 3000)
{
if(edit_request)
return;
delay_ms(20);
menuTime += 20;
}
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"1.REVIEW");
LCD_StringXY(1, 0, (s8 *)"2.EXIT");
while(1)
{
if(edit_request)
return;
key = keyscan_nb();
if(key == '1')
break;
if(key == '2')
return;
delay_ms(20);
}
}
}
void UserManagement(void)
{
u32 key;
u8 window = 0;
if(EEPROM_Diagnose() == EEPROM_ERROR)
{
EEPROM_DisplayDiagnosticError(EEPROM_ERROR);
return;
}
if(!AuthenticateAdmin())
return;
while(1)
{
CmdLCD(CLEAR_LCD);
if(window == 0)
{
LCD_StringXY(0, 0, (s8 *)"1.ADD  2.DELETE");
LCD_StringXY(1, 0, NAV_MENU_STR);
}
else if(window == 1)
{
LCD_StringXY(0, 0, (s8 *)"3.BLOCK/UNBLOCK");
LCD_StringXY(1, 0, NAV_MENU_STR);
}
else if(window == 2)
{
LCD_StringXY(0, 0, (s8 *)"4.MODIFY 5.AD PWD");
LCD_StringXY(1, 0, NAV_MENU_STR);
}
else if(window == 3)
{
LCD_StringXY(0, 0, (s8 *)"6.VIEW  7.EXIT");
LCD_StringXY(1, 0, NAV_MENU_STR);
}
while(1)
{
if(edit_request)
return;
key = keyscan_nb();
if(key == 0)
{
delay_ms(20);
continue;
}
if(key == KEY_PREVIOUS)
{
window = (window == 0) ? 3 : (window - 1);
break;
}
if(key == KEY_NEXT)
{
window = (window == 3) ? 0 : (window + 1);
break;
}
if(window == 0)
{
if(key == '1') { AddUser(); break; }
if(key == '2') { DeleteSelectedUser(); break; }
}
else if(window == 1)
{
if(key == '3') { BlockUnblockUser(); break; }
}
else if(window == 2)
{
if(key == '4') { ModifyUser(); break; }
if(key == '5') { ChangeAdminPassword(); break; }
}
else if(window == 3)
{
if(key == '6') { ViewUsers(); break; }
if(key == '7')
{
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"EXITING ADMIN");
LCD_StringXY(1, 0, (s8 *)"MODE...");
delay_s(1);
return;
}
}
}
}
}
