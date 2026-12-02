#ifndef __APP_PWM_H__
#define __APP_PWM_H__

#include "user_config.h"
#include "include.h"
#include <stdio.h>

#define MAX_PWM_DUTY (6000) // 100%占空比   (SYSCLK 4800 0000 /  8000  == 6000)
enum
{
    PWM_DUTY_100_PERCENT = 6000, // 100%占空比
    PWM_DUTY_80_PERCENT = 4800,  // 80%
    PWM_DUTY_75_PERCENT = 4500,  // 75%占空比
    PWM_DUTY_50_PERCENT = 3000,  // 50%占空比
    PWM_DUTY_30_PERCENT = 1800,  // 30%占空比
    PWM_DUTY_25_PERCENT = 1500,  // 25%占空比
};

// 由温度限制的PWM占空比 （对所有PWM通道都生效）
extern volatile u16 pwm_duty_limit_temp;
// 由于发动机不稳定，而限制的可以调节到的占空比（对所有PWM通道都生效，默认为最大占空比）
extern volatile u16 pwm_duty_limit_engine;
// 由于风扇异常，限制的可以调节到的最大占空比（对所有PWM通道都生效，默认为最大占空比）
extern volatile u16 pwm_duty_limit_fan;

extern volatile u16 pwm_ch0_duty_now;     // 当前设置的、 pwm_channle_0 的占空比
extern volatile u16 pwm_ch0_duty_request; // 存放期望调节到的 pwm_channle_0 占空比
extern volatile u16 pwm_ch0_duty_target;  // pwm_channle_0 要调整到的占空比

extern volatile u16 pwm_ch1_duty_now;     // 当前设置的第二路PWN的占空比
extern volatile u16 pwm_ch1_duty_request; // 存放期望调节到的 pwm_channle_1 占空比
extern volatile u16 pwm_ch1_duty_target;  // pwm_channle_1 要调整到的占空比

void pwm_init(void);

// 电源电压低于170V-AC,启动低压保护，电源电压高于170V-AC，关闭低压保护
void engine_pin9_scan(void);

extern u8 pwm_ch0_status_get(void); // 获取第一路PWM的运行状态
extern u8 pwm_ch1_status_get(void); // 获取第二路PWM的运行状态

extern void pwm_ch0_enable(void);
extern void pwm_ch0_disable(void);

extern void pwm_ch1_enable(void);
extern void pwm_ch1_disable(void);

void pwm_ch0_duty_set(u16 channel_duty);

/* 端口与外设寄存器自检：读回比对，被干扰改坏就重写（每秒调用一次） */
u8 pwm_pin_state_check(void);
extern volatile u8 pwm_fix_mask; // 自检修复位图（调试用）
void pwm_ch1_duty_set(u16 channel_duty);

u16 pwm_duty_target_get(u16 pwm_adjust_duty);

#endif