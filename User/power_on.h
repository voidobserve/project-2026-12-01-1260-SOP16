#ifndef __APP_POWER_ON_H__
#define __APP_POWER_ON_H__

#include "include.h"
#include "pwm.h"

/* 开机缓启动：从 0 慢慢爬到"旋钮允许的最大占空比"，避免上电瞬间灯全亮。
 *
 * 时基由 timer0 的 1 ms 中断提供：每 POWER_ON_STEP_MS 置一次 flag_power_on_tick，
 * 本模块取到 tick 才走一步（占空比按 pow() 曲线抬高，越接近满亮度涨得越快）。
 */

#define POWER_ON_STEP_MS   (13)   // 每 13 ms 走一步（历史值，改这里会改变缓启动手感）
#define POWER_ON_BASE_DUTY (60)   // 曲线起点：pow(5, mi) * 60
#define POWER_ON_STEP_VAL  (70)   // 步进计数初值（原 main.c 里的 step = 70）
#define POWER_ON_STEP_INC  (0.5f) // 每步递增（原代码是 step += 0.5）

extern volatile bit flag_power_on_tick; // 缓启动步进时间到（由 timer0 的 1 ms 中断置位）
extern volatile bit flag_power_on_busy; // 1 = 正在缓启动（timer2 中断此时不调节占空比）

/*
 * 阻塞式完成整个缓启动：内部一直等到两路占空比都达到当前上限才返回。
 * 期间照旧每轮刷新一次旋钮上限，并把占空比写进 PWM 比较寄存器。
 * 返回前会把 adjust_* 与 expect_* 同步成当前值。
 */
void power_on_handle(void);

#endif
