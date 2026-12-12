// gsm.c
#include <LPC21xx.h>
#include <string.h>

#include "types.h"
#include "uart.h"
#include "delay.h"
#include "gsm.h"
#include "lcd.h"
#include "lcd_defines.h"

#define GSM_CR              '\r'
#define GSM_LF              '\n'
#define GSM_CTRL_Z          0x1A

#define GSM_RX_BUFFER_SIZE  400

static s8 GSM_SMS_Buffer[GSM_RX_BUFFER_SIZE];
static u16 GSM_SMS_Index = 0;

static s8 GSM_SMS_Sender[32];
static s8 GSM_SMS_Message[160];
static u32 GSM_SMS_UserID = 0;

static void GSM_AppendToSMSBuffer(u8 ch)
{
    char *cmtPos;
    u16 remainLen;

    if(GSM_SMS_Index < GSM_RX_BUFFER_SIZE - 1)
    {
        GSM_SMS_Buffer[GSM_SMS_Index++] = (s8)ch;
        GSM_SMS_Buffer[GSM_SMS_Index] = '\0';
    }
    else
    {
        cmtPos = strstr((char *)GSM_SMS_Buffer, "+CMT:");
        if(cmtPos != 0 && cmtPos > (char *)GSM_SMS_Buffer)
        {
            remainLen = (u16)((char *)&GSM_SMS_Buffer[GSM_SMS_Index] - cmtPos);
            memmove(GSM_SMS_Buffer, cmtPos, remainLen);
            GSM_SMS_Index = remainLen;
            GSM_SMS_Buffer[GSM_SMS_Index++] = (s8)ch;
            GSM_SMS_Buffer[GSM_SMS_Index] = '\0';
        }
        else if(cmtPos == 0)
        {
            GSM_SMS_Index = 0;
            GSM_SMS_Buffer[GSM_SMS_Index++] = (s8)ch;
            GSM_SMS_Buffer[GSM_SMS_Index] = '\0';
        }
    }
}

u8 GSM_RxAvailable(void)
{
    return U0_RxAvailable();
}

u8 GSM_Rx(void)
{
    return U0_Rx();
}

void GSM_FlushRx(void)
{
    U0_FlushRx();
}

void GSM_SendCommand(s8 *cmd)
{
    U0_TxStr(cmd);
    U0_Tx(GSM_CR);
}

u8 GSM_WaitForResponse(s8 *expected, u32 timeout)
{
    s8 response[160];
    u32 index = 0;
    u32 elapsed = 0;
    u8 ch;

    response[0] = '\0';

    while(elapsed < timeout)
    {
        while(U0_RxAvailable())
        {
            ch = U0_Rx();

            // Preserve any unsolicited +CMT SMS bytes in GSM_SMS_Buffer
            GSM_AppendToSMSBuffer(ch);

            if(index < sizeof(response) - 1)
            {
                response[index++] = (s8)ch;
                response[index] = '\0';
            }

            if(strstr((char *)response, (char *)expected) != 0)
            {
                return 1;
            }

            if(strstr((char *)response, "ERROR") != 0)
            {
                return 0;
            }
        }

        delay_ms(1);
        elapsed++;
    }

    return 0;
}

u8 GSM_TestCommand(s8 *cmd)
{
    GSM_FlushRx();
    GSM_SendCommand(cmd);
    return GSM_WaitForResponse((s8 *)"OK", 3000);
}

static u8 GSM_DiagnosticReadResponse(
    s8 *response,
    u16 responseSize,
    u32 timeout
)
{
    u16 index = 0;
    u32 elapsed = 0;
    u8 ch;

    response[0] = '\0';

    while(elapsed < timeout)
    {
        while(U0_RxAvailable())
        {
            ch = U0_Rx();
            GSM_AppendToSMSBuffer(ch);

            if(index < responseSize - 1)
            {
                response[index++] = (s8)ch;
                response[index] = '\0';
            }
        }

        if(index > 0)
        {
            delay_ms(20);

            while(U0_RxAvailable())
            {
                ch = U0_Rx();
                GSM_AppendToSMSBuffer(ch);

                if(index < responseSize - 1)
                {
                    response[index++] = (s8)ch;
                    response[index] = '\0';
                }
            }

            return 1;
        }

        delay_ms(1);
        elapsed++;
    }

    return 0;
}

static u8 GSM_DiagnosticCheckModule(void)
{
    s8 response[64];

    GSM_FlushRx();
    GSM_SendCommand((s8 *)"AT");

    if(!GSM_DiagnosticReadResponse(response, sizeof(response), 3000))
    {
        return GSM_DIAG_MODULE_FAIL;
    }

    if(strstr((char *)response, "OK") != 0)
    {
        return GSM_DIAG_OK;
    }

    return GSM_DIAG_MODULE_FAIL;
}

static u8 GSM_DiagnosticCheckSIM(void)
{
    s8 response[96];

    GSM_FlushRx();
    GSM_SendCommand((s8 *)"AT+CPIN?");

    if(!GSM_DiagnosticReadResponse(response, sizeof(response), 3000))
    {
        return GSM_DIAG_SIM_NOT_READY;
    }

    if(strstr((char *)response, "+CPIN: READY") != 0)
    {
        return GSM_DIAG_OK;
    }

    if(strstr((char *)response, "+CPIN: SIM PIN") != 0 ||
       strstr((char *)response, "+CPIN: SIM PUK") != 0)
    {
        return GSM_DIAG_SIM_NOT_READY;
    }

    if(strstr((char *)response, "+CME ERROR: 10") != 0 ||
       strstr((char *)response, "ERROR") != 0)
    {
        return GSM_DIAG_SIM_NOT_INSERTED;
    }

    return GSM_DIAG_SIM_NOT_READY;
}

/*static u8 GSM_DiagnosticCheckNetwork(void)
{
    s8 response[96];
    char *creg;

    GSM_FlushRx();
    GSM_SendCommand((s8 *)"AT+CREG?");

    if(!GSM_DiagnosticReadResponse(response, sizeof(response), 5000))
    {
        return GSM_DIAG_NO_NETWORK;
    }

    creg = strstr((char *)response, "+CREG:");
    if(creg == 0)
    {
        return GSM_DIAG_NO_NETWORK;
    }

    if(strstr(creg, ",1") != 0 || strstr(creg, ",5") != 0)
    {
        return GSM_DIAG_OK;
    }

    if(strstr(creg, ",2") != 0)
    {
        return GSM_DIAG_NETWORK_SEARCHING;
    }

    if(strstr(creg, ",3") != 0)
    {
        return GSM_DIAG_NETWORK_DENIED;
    }

    return GSM_DIAG_NO_NETWORK;
}*/
static u8 GSM_DiagnosticCheckNetwork(void)
{
    GSM_FlushRx();
    GSM_SendCommand((s8 *)"AT+CREG?");

    if(GSM_WaitForResponse((s8 *)",1", 5000))
    {
        return GSM_DIAG_OK;
    }

    return GSM_DIAG_NO_NETWORK;
}


static u8 GSM_DiagnosticCheckSignal(void)
{
    s8 response[96];
    char *p;
    u32 value = 0;
    u8 digitFound = 0;

    GSM_FlushRx();
    GSM_SendCommand((s8 *)"AT+CSQ");

    if(!GSM_DiagnosticReadResponse(response, sizeof(response), 3000))
    {
        return GSM_DIAG_SIGNAL_UNKNOWN;
    }

    p = strstr((char *)response, "+CSQ:");
    if(p == 0)
    {
        return GSM_DIAG_SIGNAL_UNKNOWN;
    }

    p += 5;

    while(*p == ' ')
    {
        p++;
    }

    while(*p >= '0' && *p <= '9')
    {
        digitFound = 1;
        value = (value * 10) + (*p - '0');
        p++;
    }

    if(!digitFound || value == 99)
    {
        return GSM_DIAG_SIGNAL_UNKNOWN;
    }

    if(value <= 9)
    {
        return GSM_DIAG_SIGNAL_WEAK;
    }

    return GSM_DIAG_OK;
}

u8 GSM_Diagnose(void)
{
    u8 status;

    status = GSM_DiagnosticCheckModule();
    if(status != GSM_DIAG_OK) return status;

    status = GSM_DiagnosticCheckSIM();
    if(status != GSM_DIAG_OK) return status;

    status = GSM_DiagnosticCheckNetwork();
    if(status != GSM_DIAG_OK) return status;

    status = GSM_DiagnosticCheckSignal();
    if(status != GSM_DIAG_OK) return status;

    return GSM_DIAG_OK;
}

void GSM_DisplayDiagnosticError(u8 status)
{
    CmdLCD(CLEAR_LCD);

    switch(status)
    {
        case GSM_DIAG_MODULE_FAIL:
            LCD_StringXY(0, 0, (s8 *)"GSM ERROR");
            LCD_StringXY(1, 0, (s8 *)"MODULE OFF");
            break;

        case GSM_DIAG_SIM_NOT_INSERTED:
            LCD_StringXY(0, 0, (s8 *)"GSM ERROR");
            LCD_StringXY(1, 0, (s8 *)"SIM NOT INSERTED");
            break;

        case GSM_DIAG_SIM_NOT_READY:
            LCD_StringXY(0, 0, (s8 *)"GSM ERROR");
            LCD_StringXY(1, 0, (s8 *)"SIM NOT READY");
            break;

        case GSM_DIAG_NO_NETWORK:
            LCD_StringXY(0, 0, (s8 *)"GSM ERROR");
            LCD_StringXY(1, 0, (s8 *)"NO NETWORK");
            break;

        case GSM_DIAG_NETWORK_SEARCHING:
            LCD_StringXY(0, 0, (s8 *)"GSM ERROR");
            LCD_StringXY(1, 0, (s8 *)"NETWORK SEARCH");
            break;

        case GSM_DIAG_NETWORK_DENIED:
            LCD_StringXY(0, 0, (s8 *)"GSM ERROR");
            LCD_StringXY(1, 0, (s8 *)"NETWORK DENIED");
            break;

        case GSM_DIAG_SIGNAL_WEAK:
            LCD_StringXY(0, 0, (s8 *)"GSM ERROR");
            LCD_StringXY(1, 0, (s8 *)"SIGNAL VERY WEAK");
            break;

        case GSM_DIAG_SIGNAL_UNKNOWN:
            LCD_StringXY(0, 0, (s8 *)"GSM ERROR");
            LCD_StringXY(1, 0, (s8 *)"SIGNAL UNKNOWN");
            break;

        default:
            LCD_StringXY(0, 0, (s8 *)"GSM ERROR");
            LCD_StringXY(1, 0, (s8 *)"UNKNOWN ERROR");
            break;
    }

    delay_s(2);
}

u8 GSM_CheckSIM(void)
{
    GSM_FlushRx();
    GSM_SendCommand((s8 *)"AT+CPIN?");
    return GSM_WaitForResponse((s8 *)"READY", 5000);
}

/*u8 GSM_CheckNetwork(void)
{
    return (GSM_DiagnosticCheckNetwork() == GSM_DIAG_OK);
}*/
u8 GSM_CheckNetwork(void)
{
    GSM_FlushRx();
    GSM_SendCommand((s8 *)"AT+CREG?");
    return GSM_WaitForResponse((s8 *)",1", 5000);
}


u8 GSM_SetSMSMode(void)
{
    GSM_FlushRx();
    GSM_SendCommand((s8 *)"AT+CMGF=1");
    return GSM_WaitForResponse((s8 *)"OK", 5000);
}

u8 GSM_ConfigureSMS(void)
{
    GSM_FlushRx();
    GSM_SendCommand((s8 *)"AT+CNMI=1,2,0,0,0");
    if(!GSM_WaitForResponse((s8 *)"OK", 5000))
    {
        return 0;
    }
    GSM_FlushRx();
    return 1;
}

u8 GSM_Init(void)
{
    CmdLCD(CLEAR_LCD);
    LCD_StringXY(0, 0, (s8 *)"GSM INITIALIZE");
    LCD_StringXY(1, 0, (s8 *)"MODEM STARTING");
    delay_s(5);

    CmdLCD(CLEAR_LCD);
    LCD_StringXY(0, 0, (s8 *)"GSM: ATE0");
    LCD_StringXY(1, 0, (s8 *)"PLEASE WAIT");
    if(!GSM_TestCommand((s8 *)"ATE0"))
    {
        LCD_StringXY(1, 0, (s8 *)"ATE0 FAILED");
        delay_s(2);
        return 0;
    }
    LCD_StringXY(1, 0, (s8 *)"ATE0 OK");
    delay_ms(500);

    CmdLCD(CLEAR_LCD);
    LCD_StringXY(0, 0, (s8 *)"GSM: MODEM TEST");
    LCD_StringXY(1, 0, (s8 *)"CHECKING");
    if(!GSM_TestCommand((s8 *)"AT"))
    {
        LCD_StringXY(1, 0, (s8 *)"MODEM FAILED");
        delay_s(2);
        return 0;
    }
    LCD_StringXY(1, 0, (s8 *)"MODEM OK");
    delay_ms(500);

    CmdLCD(CLEAR_LCD);
    LCD_StringXY(0, 0, (s8 *)"GSM: SIM CHECK");
    LCD_StringXY(1, 0, (s8 *)"CHECKING");
    if(!GSM_CheckSIM())
    {
        LCD_StringXY(1, 0, (s8 *)"SIM FAILED");
        delay_s(2);
        return 0;
    }
    LCD_StringXY(1, 0, (s8 *)"SIM READY");
    delay_ms(500);

    CmdLCD(CLEAR_LCD);
    LCD_StringXY(0, 0, (s8 *)"GSM: NETWORK");
    LCD_StringXY(1, 0, (s8 *)"CHECKING...");
    if(!GSM_CheckNetwork())
    {
        LCD_StringXY(1, 0, (s8 *)"NETWORK RESP FAIL");
        delay_s(2);
        return 0;
    }
    LCD_StringXY(1, 0, (s8 *)"NETWORK RESP OK");
    delay_ms(500);

    CmdLCD(CLEAR_LCD);
		LCD_StringXY(0, 0, (s8 *)"GSM: SMS MODE");
LCD_StringXY(1, 0, (s8 *)"SETTING");
if(!GSM_SetSMSMode())
{
LCD_StringXY(1, 0, (s8 *)"CMGF FAILED");
delay_s(2);
return 0;
}
LCD_StringXY(1, 0, (s8 *)"TEXT MODE OK");
delay_ms(500);
// Clear any stale SMS stored on SIM so memory never fills up
GSM_TestCommand((s8 *)"AT+CMGD=1,4");
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"GSM: SMS RX");
LCD_StringXY(1, 0, (s8 *)"CONFIGURING");
if(!GSM_ConfigureSMS())
{
LCD_StringXY(1, 0, (s8 *)"CNMI FAILED");
delay_s(2);
return 0;
}
LCD_StringXY(1, 0, (s8 *)"SMS RX READY");
delay_ms(500);
GSM_ResetSMSReceiver();
CmdLCD(CLEAR_LCD);
LCD_StringXY(0, 0, (s8 *)"GSM READY");
LCD_StringXY(1, 0, (s8 *)"SMS ACTIVE");
delay_s(1);
return 1;
}
u8 GSM_SendSMS(s8 *phone, s8 *message)
{
GSM_SendCommand((s8 *)"AT+CMGF=1");
if(!GSM_WaitForResponse((s8 *)"OK", 3000))
{
return 0;
}
U0_TxStr((s8 *)"AT+CMGS=");
U0_Tx('"');
U0_TxStr(phone);
U0_Tx('"');
U0_Tx(GSM_CR);
if(!GSM_WaitForResponse((s8 *)">", 5000))
{
return 0;
}
U0_TxStr(message);
U0_Tx(GSM_CTRL_Z);
if(GSM_WaitForResponse((s8 *)"OK", 30000))
{
return 1;
}
return 0;
}
static s8 ToUpperChar(s8 c)
{
if(c >= 'a' && c <= 'z')
{
return (c - 'a') + 'A';
}
return c;
}
static u8 MatchKeywordCI(s8 *str, const char *kw, u32 len)
{
u32 i;
for(i = 0; i < len; i++)
{
if(ToUpperChar(str[i]) != kw[i])
{
return 0;
}
}
return 1;
}
// Accepts "BLOCK 1234", "block 1234", or "BLOCK U1234"
static u8 GSM_IsBlockCommand(s8 *msg, u32 *id)
{
u32 value = 0;
u32 i = 0;
u8 digitFound = 0;
while(msg[i] == ' ') i++;
if(!MatchKeywordCI(&msg[i], "BLOCK", 5))
{
return 0;
}
i += 5;
if(msg[i] != ' ')
{
return 0;
}
while(msg[i] == ' ') i++;
if(msg[i] == 'U' || msg[i] == 'u')
{
i++;
}
while(msg[i] >= '0' && msg[i] <= '9')
{
digitFound = 1;
value = (value * 10) + (msg[i] - '0');
i++;
}
if(!digitFound || msg[i] != '\0')
{
return 0;
}
*id = value;
return 1;
}
// Accepts "UNBLOCK 1234", "unblock 1234", or "UNBLOCK U1234"
static u8 GSM_IsUnblockCommand(s8 *msg, u32 *id)
{
u32 value = 0;
u32 i = 0;
u8 digitFound = 0;
while(msg[i] == ' ') i++;
if(!MatchKeywordCI(&msg[i], "UNBLOCK", 7))
{
return 0;
}
i += 7;
if(msg[i] != ' ')
{
return 0;
}
while(msg[i] == ' ') i++;
if(msg[i] == 'U' || msg[i] == 'u')
{
i++;
}
while(msg[i] >= '0' && msg[i] <= '9')
{
digitFound = 1;
value = (value * 10) + (msg[i] - '0');
i++;
}
if(!digitFound || msg[i] != '\0')
{
return 0;
}
*id = value;
return 1;
}
static u8 GSM_ParseCMT(
s8 *buffer,
s8 *sender,
u8 senderSize,
s8 *message,
u8 messageSize,
u32 *userID
)
{
char *cmt;
char *quote1;
char *quote2;
char *headerEnd;
char *msgStart;
char *msgEnd;
u32 len;
u32 id;
cmt = strstr((char *)buffer, "+CMT:");
if(cmt == 0)
{
return GSM_SMS_NONE;
}
quote1 = strchr(cmt, '"');
if(quote1 == 0)
{
return GSM_SMS_NONE;
}
quote1++;
quote2 = strchr(quote1, '"');
if(quote2 == 0)
{
return GSM_SMS_NONE;
}
len = (u32)(quote2 - quote1);
if(len >= senderSize)
{
len = senderSize - 1;
}
memcpy(sender, quote1, len);
sender[len] = '\0';
headerEnd = strstr(quote2, "\r\n");
if(headerEnd == 0)
{
return GSM_SMS_NONE;
}
msgStart = headerEnd + 2;
if(*msgStart == '\0')
{
return GSM_SMS_NONE;
}
msgEnd = strstr(msgStart, "\r\n");
if(msgEnd == 0)
{
return GSM_SMS_NONE;
}
len = (u32)(msgEnd - msgStart);
if(len >= messageSize)
{
len = messageSize - 1;
}
memcpy(message, msgStart, len);
message[len] = '\0';
while(len > 0)
{
if(message[len - 1] == '\r' ||
message[len - 1] == '\n' ||
message[len - 1] == ' ')
{
message[len - 1] = '\0';
len--;
}
else
{
break;
}
}
if(GSM_IsBlockCommand(message, &id))
{
*userID = id;
return GSM_SMS_BLOCK;
}
if(GSM_IsUnblockCommand(message, &id))
{
*userID = id;
return GSM_SMS_UNBLOCK;
}
*userID = 0;
return GSM_SMS_OTHER;
}
u8 GSM_ReadSMS(
s8 *sender,
u8 senderSize,
s8 *message,
u8 messageSize,
u32 *userID
)
{
u8 ch;
u8 result;
while(U0_RxAvailable())
{
ch = U0_Rx();
GSM_AppendToSMSBuffer(ch);
}
if(strstr((char *)GSM_SMS_Buffer, "+CMT:") == 0)
{
return GSM_SMS_NONE;
}
result = GSM_ParseCMT(
GSM_SMS_Buffer,
sender,
senderSize,
message,
messageSize,
userID
);
if(result != GSM_SMS_NONE)
{
GSM_SMS_Index = 0;
GSM_SMS_Buffer[0] = '\0';
}
return result;
}
u8 GSM_CheckSMS(void)
{
return GSM_ReadSMS(
GSM_SMS_Sender,
sizeof(GSM_SMS_Sender),
GSM_SMS_Message,
sizeof(GSM_SMS_Message),
&GSM_SMS_UserID
);
}
void GSM_ResetSMSReceiver(void)
{
GSM_SMS_Index = 0;
GSM_SMS_Buffer[0] = '\0';
GSM_SMS_Sender[0] = '\0';
GSM_SMS_Message[0] = '\0';
GSM_SMS_UserID = 0;
GSM_FlushRx();
}
