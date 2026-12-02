#ifndef __APP_SYS_GUARD_H__
#define __APP_SYS_GUARD_H__

#include "include.h"

/*
    守护（三层，效果类似"守护进程"）

    L1 硬件看门狗：WDT 用独立的 32K 时钟，**不受 HIRC 温漂影响**。
       复位时间 = 1/32768 * 256 * 分频系数：
           分频 0x7 (128) → 约 1.0 s      0x8 (256) → 约 2.0 s
           分频 0x6 (64)  → 约 0.5 s      0xF (32768) → 约 256 s
       只在主循环（和缓启动那个阻塞循环）里喂狗。主循环一旦停住，狗必然咬 → 自动复位，
       不需要人去拔电。

    L2 心跳监督（1ms 中断里跑）：主循环 SYS_GUARD_HANG_MS 没来喂心跳，就认为"应用僵死"，
       在中断里**直接把灯拉回能亮的状态**（改 target，不依赖已死的主循环）。
       PWM 是硬件输出，主循环死了它照样跑，所以这一步真的能让灯亮回来。

    L3 每秒自检：关键变量范围校验 + 重写中断使能位。防的是"干扰把某个中断使能打掉，
       那个中断再也不来"这类软故障（表现就是亮度不动、旋钮没反应）。

    万一上板发现看门狗配置不对导致反复复位：把 SYS_GUARD_WDT_ENABLE 改成 0 即可，
    L2/L3 仍然生效。
*/

#define SYS_GUARD_WDT_ENABLE   (1)   // 1=打开硬件看门狗（L1）。上板异常时改 0
#define SYS_GUARD_WDT_PRESCALE (0x8) // 分频 256 → 复位时间约 2.0 s
#define SYS_GUARD_HANG_MS      (200) // 主循环这么久没喂心跳就认为僵死
#define SYS_GUARD_P02_ENABLE   (1)   // 1=P02 当心跳输出（500ms 翻转一次）
#define SYS_GUARD_HANG_MAX     (255) // 只用来计数记录，不参与判决（复位交给看门狗）

extern volatile u16 sys_guard_hb_ms;   // 距离上次喂心跳过去了多少 ms
extern volatile u8 sys_guard_hang_cnt; // 累计检测到多少次"僵死"（诊断用，掉电清零）

/* 配置并启动看门狗（在进入主循环之前、缓启动之前调用） */
void sys_guard_init(void);

/* 主循环每轮、以及缓启动那个阻塞循环里都要调用：喂狗 + 清心跳计时 */
void sys_guard_feed(void);

/* 放在 timer0 的 1ms 中断里：僵死检测 + 把灯拉回能亮的状态 */
void sys_guard_tick(void);

/* 锁存"上次是不是看门狗复位" —— 必须在 main() 第一句调用（早于任何写 WDT 的操作） */
void sys_guard_latch_reset_cause(void);

/* 返回锁存结果：1 = 上次是看门狗复位 */
u8 sys_guard_check_reset_cause(void);

/* 每秒一次：变量范围/不变量校验 + 端口寄存器自检 + 重写中断使能位 */
void sys_guard_self_check(void);

/* 自愈动作计数：干扰发生了没有、自愈跑了没有（串口打印用） */
extern volatile u8 sg_port_fix_cnt; // 端口/外设寄存器被改坏并修回来的次数
extern volatile u8 sg_clamp_cnt;    // 变量越界被钳位的次数
extern volatile u8 sg_ea_lost_cnt;  // 主循环里发现总中断被关掉的次数

#endif
