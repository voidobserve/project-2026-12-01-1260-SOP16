// encoding UTF-8
/* ==========================================================================
 * 开机缓启动
 * 从上电开始把两路占空比从 0 缓慢抬到"旋钮允许的最大值"，避免上电瞬间灯全亮。
 * 时基来自 timer0 的 1 ms 中断（flag_power_on_tick），本模块只负责"取 tick、走一步"。
 * ========================================================================== */
#include "power_on.h"
#include "user_config.h"
#include <math.h>

volatile bit flag_power_on_tick = 0; // 由 timer0 的 1 ms 中断每 13 ms 置位一次
volatile bit flag_power_on_busy = 0; // 1 = 正在缓启动

static float power_on_step_val = POWER_ON_STEP_VAL; // 曲线用的步进计数（原 step）

/* 走一步：按 pow(5, mi) * 60 抬高两路占空比，并把结果限制在 100% 以内。
   注意 pow() 是浮点，只在开机这 6 秒里跑，主循环里不用。 */
static void power_on_step(void)
{
    float mi;

    if (pwm_ch0_duty_now < MAX_PWM_DUTY && pwm_ch1_duty_now < MAX_PWM_DUTY) {
        mi = (power_on_step_val - 1) / (253 / 3) - 1;
        power_on_step_val += POWER_ON_STEP_INC;
        pwm_ch0_duty_now = pow(5, mi) * POWER_ON_BASE_DUTY;
        pwm_ch1_duty_now = pwm_ch0_duty_now;
    }

    if (pwm_ch0_duty_now >= MAX_PWM_DUTY || pwm_ch1_duty_now >= MAX_PWM_DUTY) {
        pwm_ch0_duty_now = MAX_PWM_DUTY;
        pwm_ch1_duty_now = MAX_PWM_DUTY;
    }
}

void power_on_handle(void)
{
    pwm_ch0_duty_now = 0;
    pwm_ch1_duty_now = 0;
    flag_power_on_busy = 1; // 告诉 timer2 中断：现在别自己调占空比

    /* 等到两路都到当前上限才退出。上限会随旋钮变化，所以每轮都刷新一次。 */
    while (pwm_ch0_duty_now < pwm_duty_limit_knob || pwm_ch1_duty_now < pwm_duty_limit_knob) {
        sys_guard_feed();    // 缓启动最多阻塞 6.6s，这里必须喂狗，否则会被看门狗咬
        knob_limit_update(); // 重新读旋钮，更新 pwm_duty_limit_knob

        if (flag_pwm_duty_sub) { // 缓启动期间把这个节拍丢掉，别让它攒到缓启动之后
            flag_pwm_duty_sub = 0;
        }

        if (flag_power_on_tick) { // 13 ms 到点
            flag_power_on_tick = 0;
            power_on_step();
        }

        pwm_ch0_duty_set(pwm_ch0_duty_now);
        pwm_ch1_duty_set(pwm_ch1_duty_now);
    }

    /* 缓启动结束，立刻把"当前值"同步给目标值，后面主循环从这里接着调。
       注意：不要同步 expect_*。它还要再乘一次旋钮系数，赋成当前值会让灯变暗。 */
    {
        u16 cur_ch0, cur_ch1;

        SYS_ENTER_CRITICAL();
        cur_ch0 = pwm_ch0_duty_now;
        cur_ch1 = pwm_ch1_duty_now;
        SYS_EXIT_CRITICAL();

        SYS_ENTER_CRITICAL();
        pwm_ch0_duty_target = cur_ch0;
        pwm_ch1_duty_target = cur_ch1;
        SYS_EXIT_CRITICAL();
    }

    flag_power_on_busy = 0; // 退出缓启动
}
