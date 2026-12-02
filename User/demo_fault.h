#ifndef __APP_DEMO_FAULT_H__
#define __APP_DEMO_FAULT_H__

#include "include.h"

/*
    故障注入（只用于裸板验证"自恢复到底能不能救回来"）

    打开 DEMO_FAULT_INJECT 后，主循环每 DEMO_FAULT_PERIOD_S 秒故意"搞坏"一样东西，
    然后看串口日志里自愈计数（pt/cl/ea）和中断增量（t2）有没有变化、系统有没有恢复：

        kind=0  写坏端口/PWM 寄存器    -> 期望：1 秒内自愈重写，pt 计数 +1，灯不受影响
        kind=1  关掉 TMR2/ADC/TMR1 中断 -> 期望：t2 增量掉到 0，下一秒自愈重开，t2 恢复
        kind=2  把占空比变量写成越界值  -> 期望：1 秒内被钳位，cl 计数 +1，灯亮度不跳
        kind=3  停止喂狗               -> 期望：200ms 后僵死自救把灯拉到上限，2 秒后看门狗复位，
                                        重新上电后 reset: wdt=1 且（保持区有效时）path: RESTORE

    注意：这是调试开关，量产必须为 0；默认也是 0，需要验证时再改成 1。
*/

/* 主循环每秒调用一次（内部按 DEMO_FAULT_PERIOD_S 节流） */
void demo_fault_inject(void);

/* 0 = 停止喂狗（kind=3 注入后置 0，靠看门狗复位恢复）。复位后由启动代码清回 1。 */
extern volatile bit demo_fi_feed_enable;

#endif
