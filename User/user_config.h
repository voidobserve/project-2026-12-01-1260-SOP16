#ifndef __APP_USER_CONFIG_H__
#define __APP_USER_CONFIG_H__

#include "include.h" // 芯片官方提供的头文件

/* ==========================================================================
 * 临界区
 * 8 位机上 u16/u32 的读写要拆成两条以上指令，中断插在中间会读到"撕裂值"
 * （高字节是新值、低字节还是旧值）。只用于主循环访问"中断里也会改"的多字节变量，
 * 每次只包 1~2 行，不允许嵌套。
 * ========================================================================== */
extern bit sys_ea_bak; // 进入临界区前的总中断状态

#define SYS_ENTER_CRITICAL()                                                                                           \
    do {                                                                                                               \
        sys_ea_bak = IE_EA;                                                                                            \
        IE_EA = 0;                                                                                                     \
    } while (0)

#define SYS_EXIT_CRITICAL()                                                                                            \
    do {                                                                                                               \
        if (sys_ea_bak) {                                                                                              \
            IE_EA = 1;                                                                                                 \
        }                                                                                                              \
    } while (0)

// MY_DEBUG:
/*
    DEMO_BENCH_MODE：demo 板专用（裸板时旋钮/温度/风扇/发动机四路模拟输入全部悬空，
    读数全是噪声，会把保护动作全部触发，日志也就没法看）。
    打开后：四路保护动作全部旁路（limit 强制满量程），只保留守护、自愈、串口打印。
    ★ 只旁路"保护效果"，发动机检测的算法和 timer3 时间片一行不动；量产必须改成 0。
*/
#define DEMO_BENCH_MODE (0)

#if DEMO_BENCH_MODE
#define DEMO_BYPASS_KNOB_LIMIT   (0) // 旁路旋钮限幅（1=只在裸板上用，样机测试要保护动作真生效）
#define DEMO_BYPASS_TEMP_LIMIT   (0) // 旁路温度保护（1=只在裸板上用）
#define DEMO_BYPASS_FAN_LIMIT    (0) // 旁路风扇保护（1=只在裸板上用）
#define DEMO_BYPASS_ENGINE_LIMIT (0) // 旁路发动机降功率（1=只在裸板上用，只旁路效果不碰检测）
#endif

/*
    故障注入：每隔一段时间故意写坏寄存器/变量/停喂狗，看自恢复能不能救回来。
    和 DEMO_BENCH_MODE 是**独立**开关：
        裸板跑自恢复验证时：DEMO_BENCH_MODE=1 + DEMO_FAULT_INJECT=1
        样机常规测试时    ：DEMO_BENCH_MODE=0 + DEMO_FAULT_INJECT=0（生产）
    量产必须为 0。
*/
#define DEMO_FAULT_INJECT   (0)
#define DEMO_FAULT_PERIOD_S (10) // 每 N 秒注入一种故障，4 种循环

#define USE_MY_DEBUG 0 // 1=打开串口打印（只用于 demo 板调试；量产必须改回 0）

// MY_DEBUG:
/*
    测试引脚：
    使用 P00 作为 串口打印输出 （实际用到的芯片的第4脚）
    rf检测引脚 用 P01 代替 P03
    pwm_channel_1 输出引脚 用 P05 代替 P15
    用 p06 代替 xx
*/
#define USE_MY_TEST_PIN 0 // 是否使用测试用的引脚（开发板没有相关的引脚，用其他空闲的引脚来代替）

// MY_DEBUG:
#define USE_MY_TEST_433_REMOTE 0 // 是否使用测试用的433遥控器按键，用于修改特定值，观察变化

#if USE_MY_DEBUG
#include <stdio.h>
#endif // #if USE_MY_DEBUG

#define ARRAY_SIZE(n) (sizeof(n) / sizeof(n[0]))

// tmr1配置成每10ms产生一次中断，计数值加一，
// 这里定义时间对应的计数值
#define TMR1_CNT_5_MINUTES 30000UL // 5min

// 在热敏电阻端检测的电压值与温度对应的关系，电压值单位：mV
#define VOLTAGE_TEMP_75 (3050) // 这一个值在客户那边测试出来是74摄氏度,对应的电压是3.1V（实际测得是在2.73V左右）

// #define VOLTAGE_TEMP_65 (3388) // 65摄氏度对应的电压值
// #define VOLTAGE_TEMP_50 (3924) // 50摄氏度对应的电压值

// 温度状态定义
enum
{
    TEMP_NORMAL,   // 正常温度
    TEMP_75,       // 超过75摄氏度（±5摄氏度）
    TEMP_75_5_MIN, // 超过75摄氏度（±5摄氏度）5min
};

#define ADC_VAL_WHEN_UNSTABLE (2243) // 9脚检测到电压不稳定、发动机功率不足时，对应的的阈值，大于该值就认为不稳定

/*
    1脚电压低于4.3V时，14，15脚输出25%占空比，
    1脚电压高于4.5V时，14，15脚输出100%占空比

    检测时使用VCCA作为参考电压，客户测试VCC对GND的电压为4.87V
    那么，使用VCCA作为参考电压，adc 12位精度
    4.30 V 对应的ad值是  4300 / 4870 * 4096  == 3616.59
    4.50 V 对应的ad值是  4500 / 4870 * 4096  == 3784.80
*/
#define ADC_REF_VOLTAGE_FAN     ((u16)4870) // 检测风扇一侧的ad值时，使用的参考电压，单位：mV
#define ADC_VAL_WHEN_FAN_ERR    (u16)((u32)4300 * 4096 / ADC_REF_VOLTAGE_FAN) // 风扇异常时，对应的ad值
#define ADC_VAL_WHEN_FAN_NORMAL (u16)((u32)4500 * 4096 / ADC_REF_VOLTAGE_FAN) // 风扇正常时，对应的ad值

// 累计检测风扇工作正常多少时间，才认为是真的工作正常，并更新对应的状态，单位：ms （例如，累计检测风扇正常工作5s，才将风扇的状态更新为工作正常）
#define FAN_SCAN_TIMES_WHEN_NORMAL (8000)
// 累计检测风扇工作异常多少时间，才认为是真的工作异常，并更新对应的状态，单位：ms （例如，累计检测风扇工作异常5s，才将风扇的状态更新为工作异常）
#define FAN_SCAN_TIMES_WHEN_ERR (50)

// 定义风扇状态
enum FAN_STATUS
{
    FAN_STATUS_NORMAL = 0,
    FAN_STATUS_ERROR,
};

#include "flash.h"
#include "pwm.h"
#include "adc.h"
#include "timer0.h" // 定时器0
#include "timer1.h"
#include "timer2.h"
#include "timer3.h"
#include "knob.h" // 旋钮调光头文件
#include "rf.h"
#include "key.h"
#include "fan.h"
#include "power_on.h"
#include "sys_guard.h"
#include "sys_retain.h"
#include "dbg.h"
#include "demo_fault.h"

#include "engine.h" // 发动机

#endif
