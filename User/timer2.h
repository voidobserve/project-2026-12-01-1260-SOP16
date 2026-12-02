#ifndef __APP_TIMER2_H__
#define __APP_TIMER2_H__

#include "user_config.h"

extern volatile bit flag_pwm_duty_add; // 标志位，pwm占空比递增时间到来
extern volatile bit flag_pwm_duty_sub; // 标志位，pwm占空比递减时间到来

void timer2_config(void);

extern volatile u16 timer2_isr_cnt; // 中断存活计数（串口打印用）

#endif