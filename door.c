#include <LPC21xx.h>
#include "door.h"
#include "door_cgram.h"
#include "delay.h"

#define MOTOR_IN1 20
#define MOTOR_IN2 21

#define DOOR_MOTOR_TIME 2000
#define DOOR_OPEN_TIME  10000

void Door_Init(void)
{
    /* Clear PINSEL1 bits [11:8] so both P0.20 and P0.21 are GPIO */
    PINSEL1 &= ~(0x00000F00UL);

    IODIR0 |= (1UL << MOTOR_IN1);
    IODIR0 |= (1UL << MOTOR_IN2);

    Door_Stop();
}

void Door_Stop(void)
{
    IOCLR0 = (1UL << MOTOR_IN1);
    IOCLR0 = (1UL << MOTOR_IN2);
}

void Door_Open(void)
{
    IOSET0 = (1UL << MOTOR_IN1);
    IOCLR0 = (1UL << MOTOR_IN2);

    delay_ms(DOOR_MOTOR_TIME);

    Door_Stop();
}

void Door_Close(void)
{
    IOCLR0 = (1UL << MOTOR_IN1);
    IOSET0 = (1UL << MOTOR_IN2);

    delay_ms(DOOR_MOTOR_TIME);

    Door_Stop();
}

void Door_AccessSequence(void)
{
    /* Stage 1: Motor forward -> Door Opening */
    Door_Open_Display();
    Door_Open();

    /* Stage 2: Motor stopped -> Door Opened (Hold 10s) */
    Door_Opened_Display();
    delay_ms(DOOR_OPEN_TIME);

    /* Stage 3: Motor reverse -> Door Closing */
    Door_Close_Display();
    Door_Close();

    /* Stage 4: Motor stopped -> Door Closed */
    Door_Closed_Display();
    delay_s(2);
}
