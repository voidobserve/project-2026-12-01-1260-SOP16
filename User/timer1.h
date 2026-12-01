#ifndef __APP_TIMER1_H__
#define __APP_TIMER1_H__

#include "include.h"

extern volatile u32 timer1_tick_cnt; // 定时器TMR1的计数值（每次在中断服务函数中会加一，用于累计温度过热的时间）

void timer1_config(void);  // 配置定时器，定时器默认关闭
void timer1_enable(void);  // 开启定时器，开始计时
void timer1_disable(void); // 关闭定时器，清空计数值

#endif
