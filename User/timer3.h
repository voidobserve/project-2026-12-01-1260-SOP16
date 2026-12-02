#ifndef __APP_TIMER3_H__
#define __APP_TIMER3_H__

#include "user_config.h"

void timer3_config(void);

extern volatile u16 timer3_isr_cnt; // 中断存活计数（串口打印用）

#endif