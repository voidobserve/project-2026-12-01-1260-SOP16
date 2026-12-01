#include "sys_guard.h"
#include "user_config.h"

volatile u16 sys_guard_hb_ms = 0;   // 距离上次喂心跳过去了多少 ms
volatile u8 sys_guard_hang_cnt = 0; // 累计检测到多少次"僵死"

void sys_guard_init(void)
{
#if SYS_GUARD_WDT_ENABLE
    /*
        配置顺序按原厂手册：先写 0x55 才允许改预分频，再写 CON，最后写 0xCC 启动。
        WDT 的时钟是独立的 32K，不是 HIRC，所以温漂/主时钟跑飞都不影响它。
    */
    WDT_KEY = WDT_KEY_VAL(0x55);                        // 允许访问/设置预分频
    WDT_CON = WDT_PRESCALE_SEL(SYS_GUARD_WDT_PRESCALE); // 只设分频，中断功能保持关闭(=复位功能)
    WDT_KEY = WDT_KEY_VAL(0xAA);                        // 先喂一次，清掉 pending
    WDT_KEY = WDT_KEY_VAL(0xCC);                        // 启动看门狗
#endif
    sys_guard_hb_ms = 0;
}

void sys_guard_feed(void)
{
    sys_guard_hb_ms = 0; // 主循环还活着
#if SYS_GUARD_WDT_ENABLE
    WDT_KEY = WDT_KEY_VAL(0xAA); // 喂狗并清 pending
#endif
}

void sys_guard_tick(void)
{
    if (sys_guard_hb_ms < SYS_GUARD_HANG_MS) {
        sys_guard_hb_ms++;
        return;
    }

    /* 主循环已经 SYS_GUARD_HANG_MS 没来喂心跳了，认为它僵死 */
    sys_guard_hb_ms = 0;
    if (sys_guard_hang_cnt < SYS_GUARD_HANG_MAX) {
        sys_guard_hang_cnt++;
    }

    /*
        第一级自救：不依赖主循环，直接把"要调到的占空比"设成当前上限。
        PWM 是硬件输出，定时器 2 的中断还活着，会把占空比慢慢爬到 target，
        所以即使主循环彻底卡死，灯也会亮起来（然后等看门狗复位）。
    */
    if (0 == pwm_ch0_duty_target) {
        pwm_ch0_duty_target = pwm_duty_limit_knob;
    }
    if (0 == pwm_ch1_duty_target) {
        pwm_ch1_duty_target = pwm_duty_limit_knob;
    }
    if (0 == pwm_ch0_duty_request) {
        pwm_ch0_duty_request = MAX_PWM_DUTY;
    }
    if (0 == pwm_ch1_duty_request) {
        pwm_ch1_duty_request = MAX_PWM_DUTY;
    }

    adc_state = ADC_STATUS_NONE; // ADC 轮询状态机强行拉回起点，下一拍会重新选通道
}

void sys_guard_self_check(void)
{
    /* 1) 关键变量范围校验：干扰把 RAM 改坏时，这些决定灯亮灭的变量会跑出合法范围 */
    if (pwm_ch0_duty_request > MAX_PWM_DUTY) {
        pwm_ch0_duty_request = MAX_PWM_DUTY;
    }
    if (pwm_ch1_duty_request > MAX_PWM_DUTY) {
        pwm_ch1_duty_request = MAX_PWM_DUTY;
    }
    if (pwm_ch0_duty_target > MAX_PWM_DUTY) {
        pwm_ch0_duty_target = MAX_PWM_DUTY;
    }
    if (pwm_ch1_duty_target > MAX_PWM_DUTY) {
        pwm_ch1_duty_target = MAX_PWM_DUTY;
    }
    if (pwm_duty_limit_knob > MAX_PWM_DUTY) {
        pwm_duty_limit_knob = MAX_PWM_DUTY;
    }
    if (pwm_duty_limit_temp > MAX_PWM_DUTY) {
        pwm_duty_limit_temp = MAX_PWM_DUTY;
    }
    if (pwm_duty_limit_fan > MAX_PWM_DUTY) {
        pwm_duty_limit_fan = MAX_PWM_DUTY;
    }
    if (pwm_duty_limit_engine > MAX_PWM_DUTY) {
        pwm_duty_limit_engine = MAX_PWM_DUTY;
    }

    /* 2) 重写中断使能位：干扰可能把 IE 里某一位打掉，那个中断就再也不来了。
          这几句都是幂等写（写的是同一个值），重复写没有副作用。 */
    __EnableIRQ(TMR0_IRQn); // 1ms 时基（缓启动、按键扫描都靠它）
    __EnableIRQ(TMR2_IRQn); // 433 解码
    __EnableIRQ(TMR3_IRQn); // ADC 轮询
    __EnableIRQ(ADC_IRQn);  // ADC 转换完成
    IE_EA = 1;              // 总中断
}
