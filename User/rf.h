#ifndef __APP_RF_H__
#define __APP_RF_H__

#include "user_config.h"
#include "key.h"

#define RF_ENABLE_PIN P11 // 检测是否有433功能的引脚

#ifdef USE_MY_TEST_PIN // 旧版的编译器会报警告，要加上这一对#ifdef语句
#if USE_MY_TEST_PIN
#define RFIN_PIN P01 // rf信号接收引脚 （测试时使用）
#else
#define RFIN_PIN P03 // rf信号接收引脚， P03 芯片第6脚
#endif               // #if USE_MY_TEST_PIN
#endif               // #ifdef USE_MY_TEST_PIN // 旧版的编译器会报警告，要加上这一对#ifdef语句

/*
    按键的扫描周期，单位：ms
    用在定时器中断，注意不能超过变量的最大值
    这里已经调试好了，不推荐再修改
*/
#define RF_KEY_SCAN_CIRCLE_TIMES (10) // 按键扫描周期，单位 ms（越小越跟手，CPU 负载越高）
/*
    按键保持窗口（超时保持）
    遥控器按住时是一帧一帧发的，一帧含帧间隔实测约 64ms；如果某个扫描周期里没收到新帧
    就立刻返回"没按键"，按键会在帧与帧之间闪断，长按/持续按下数不到。
    这里给 3 帧的窗口：窗口内即使没有新帧，也仍然认为按键按着。
    换算：3 x 64ms ≈ 192ms，按 10ms 的扫描周期 = 19 次（扫描周期改大/改小时次数自动跟着变，窗口不变）。
    为什么不用历史工程的 4 帧/250ms：那边扫描周期也是 10ms，但窗口给到 250ms 时，
    press_cnt 会提前涨满，把长按（750ms）和对码（900ms）的门限各拉早约 150ms，容易误触发对码。
*/
#define RF_KEY_HOLD_TIMES               ((u16)(64 * 3 / RF_KEY_SCAN_CIRCLE_TIMES))
#define RF_KEY_FILTER_TIMES             (0)   // 按键消抖次数
#define RF_LONG_PRESS_TIME_THRESHOLD_MS (750) // 长按时间阈值（单位：ms）
#define RF_HOLD_PRESS_TIME_THRESHOLD_MS                                                                                \
    (150) // 长按持续(不松手)的时间阈值(单位：ms)，每隔 xx 时间认为有一次长按持续事件

#define RF_KEY_CLICK_DELAY_MS    (200) // 抬起后等"连击"的时间，单位 ms（超过就判定单击）
#define RF_KEY_DUTY_STEP_PERCENT (5)   // 遥控器每按一次调节多少个百分点
#define RF_KEY_DUTY_STEP         ((u16)(PWM_DUTY_100_PERCENT * RF_KEY_DUTY_STEP_PERCENT / 100)) // 换算成占空比步长
#define RF_KEY_TEST_DUTY_STEP    (500)  // 测试按键 13/15/16/17 的调节步长
#define RF_ADDR_VALID_FLAG       (0xC5) // 遥控器地址"已记录"的标记值

#define RF_ADJUST_TOTAL_TIMES_FOR_HOLD (6000) // 长按调节亮度的总时间（从0%占空比 调节到 100%占空比的时间），单位：ms
#define RF_LEARN_TIMES                 ((u16)60000) // 每次上电后，可以进行对码的时间，单位：ms

// 定义rf按键键值，键值在波形上看是从左到右排列
// 低4位才是按键键值

// 改为使用 NO_KEY

// 控制两路PWM遥控器的按键：
#define RF_KEY_ID_1 (0x14 & 0xFF) // R1C1，第一行第一列
#define RF_KEY_ID_2 (0x18 & 0xFF) // R1C2
#define RF_KEY_ID_3 (0x10 & 0xFF) // R2C1
#define RF_KEY_ID_4 (0x15 & 0xFF)
#define RF_KEY_ID_5 (0x05 & 0xFF)
#define RF_KEY_ID_6 (0x08 & 0xFF)
#define RF_KEY_ID_7 (0x06 & 0xFF)
#define RF_KEY_ID_8 (0x09 & 0xFF)
// 控制一路PWM遥控器的按键键值：
#define RF_KEY_ID_9  (0x98 & 0x0F)
#define RF_KEY_ID_10 (0x94 & 0x0F)
#define RF_KEY_ID_11 (0x92 & 0x0F)
#define RF_KEY_ID_12 (0x91 & 0x0F)

// 定义存放rf遥控器的相关信息的结构体类型：
typedef struct
{
    u32 rf_addr;
    u8 rf_remote_type; // 记录遥控器的类型，0--无效，1--单路PWM遥控器，2--1+2两路PWM遥控器
    u8 is_addr_valid;  // 按键地址是否有效（非0xC5--未记录按键地址，0xC5--记录了按键地址）
} rf_remote_t;

extern volatile u8 rf_learn_step;       // 标志位，是否处于rf对码模式
extern volatile bit flag_rf_enable;     // 标志位，是否使能rf遥控器的功能
extern volatile bit flag_rf_data_ready; // 是否接收到了rf信号
extern volatile u32 rf_raw;             // 存放接收到的rf数据
extern volatile struct key_driver_param rf_key_param;

extern void rf_key_handle(void);

extern void rf_init(void);

#endif