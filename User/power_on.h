#ifndef __APP_POWER_ON_H__
#define __APP_POWER_ON_H__

#include "include.h"
#include "pwm.h"

/* 开机缓启动：从 0 慢慢爬到"旋钮允许的最大占空比"，避免上电瞬间灯全亮。
 *
 * 时基由 timer0 的 1 ms 中断提供：每 POWER_ON_STEP_MS 置一次 flag_power_on_tick，
 * 本模块取到 tick 才走一步（整数累加器，占空比线性抬高，总时长见 POWER_ON_TOTAL_MS）。
 */

#define POWER_ON_TOTAL_MS        (8000) // 缓启动总时长，ms（8000 = 8 秒）；改这里就是改上电渐亮的速度
#define POWER_ON_RESTORE_WAIT_MS (30)   // 复位后跳过缓启动：等旋钮 ADC 出数的时间（ms）

extern volatile bit flag_power_on_tick; // 缓启动步进时间到（由 timer0 的 1 ms 中断置位）
extern volatile bit flag_power_on_busy; // 1 = 正在缓启动（timer2 中断此时不调节占空比）

/*
 * 阻塞式完成整个缓启动：内部一直等到两路占空比都达到当前上限才返回。
 * 期间照旧每轮刷新一次旋钮上限，并把占空比写进 PWM 比较寄存器。
 * 返回前会把 adjust_* 与 expect_* 同步成当前值。
 */
void power_on_handle(void);

/* 复位后跳过缓启动：等旋钮 ADC 出数，然后按保持区里的状态直接到位。
   只在 sys_retain_is_valid() 为真时调用。 */
void power_on_restore(u8 lamp_on_if_unknown);

#endif
