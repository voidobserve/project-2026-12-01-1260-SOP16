#ifndef __APP_TIMER0_H__
#define __APP_TIMER0_H__

#include "include.h"

#include <stdio.h>
#include "adc.h"

extern volatile bit flag_sys_second; // 1 秒节拍（timer0 中断里置位，主循环清零）

void timer0_config(void);

#endif
