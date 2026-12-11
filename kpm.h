#ifndef KPM_H
#define KPM_H

#include "types.h"

void Init_KPM(void);
u32 colscan(void);
u32 rowcheck(void);
u32 colcheck(void);
u32 keyscan(void);
u32 readnum(void);
u32 ReadNumLCD(void);
u32 keyscan_nb(void);

#define PASSWORD_TIMEOUT    0xFFFFFFFFUL

#endif
