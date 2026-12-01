#include "fan.h"

void fan_pin_config(void)
{
    // 初始化控制风扇开关的引脚：
    P1_MD0 &= ~(GPIO_P12_MODE_SEL(0x3));
    P1_MD0 |= (GPIO_P12_MODE_SEL(0x1)); // 输出模式
    FOUT_S12 = GPIO_FOUT_AF_FUNC;       // 选择AF功能输出

    P12 = 0; // 低电平，表示开启风扇
}

//
void fan_update(void)
{
    u16 duty_ch0, duty_ch1;

    SYS_ENTER_CRITICAL(); // 两路实际占空比由 TMR2 中断改写
    duty_ch0 = pwm_ch0_duty_now;
    duty_ch1 = pwm_ch1_duty_now;
    SYS_EXIT_CRITICAL();

    // 如果两路PWM都低于 10%， 控制脚 输出高电平
    if (duty_ch0 < ((u16)MAX_PWM_DUTY * 10 / 100) && duty_ch1 < ((u16)MAX_PWM_DUTY * 10 / 100)) {
        P12 = 1; // 高电平，表示关闭风扇
    } else {
        /* 如果有一路PWM大于10%占空比 */
        P12 = 0; // 低电平，表示开启风扇
    }
}
