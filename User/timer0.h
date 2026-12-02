#ifndef __APP_TIMER0_H__
#define __APP_TIMER0_H__

#include "include.h"

#include <stdio.h>
#include "adc.h"

extern volatile bit flag_sys_second;   // 1 秒节拍（timer0 中断里置位，主循环清零）
extern volatile bit flag_sys_half_sec; // 500ms 节拍（P02 心跳用）

void timer0_config(void);

extern volatile u16 timer0_isr_cnt; // 中断存活计数（串口打印用）

#endif
