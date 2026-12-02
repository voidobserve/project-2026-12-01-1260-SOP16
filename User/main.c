/**
 ******************************************************************************
 * @file    main.c
 * @brief   主程序：外设初始化顺序 + 主循环调度
 *
 * 初始化顺序：系统时钟 -> 引脚 -> PWM -> ADC -> 定时器 -> 433 遥控 -> 守护
 * 主循环：旋钮限幅 -> 温度/风扇/发动机限幅 -> 按键 -> 目标占空比 -> 守护自检
 ******************************************************************************
 */

/* Includes ------------------------------------------------------------------*/
#include "user_config.h"
#include "include.h"
#include <stdio.h>

bit sys_ea_bak; // SYS_ENTER_CRITICAL()/SYS_EXIT_CRITICAL() 用的 EA 备份，见 user_config.h

volatile u16 main_loop_cnt = 0; // 主循环圈数（串口打印用）

#if USE_MY_DEBUG // 打印串口配置

#define UART0_BAUD      115200
#define USER_UART0_BAUD ((SYSCLK - UART0_BAUD) / (UART0_BAUD))
// 重写puchar()函数
char putchar(char c)
{
    while (!(UART0_STA & UART_TX_DONE(0x01)))
        ;
    UART0_DATA = c;
    return c;
}

void main_debug_config(void)
{
    P0_MD0 &= ~(GPIO_P00_MODE_SEL(0x3));
    P0_MD0 |= GPIO_P00_MODE_SEL(0x1);               // 配置为输出模式
    FOUT_S00 |= GPIO_FOUT_UART0_TX;                 // 配置为UART0_TX
    UART0_BAUD1 = (USER_UART0_BAUD >> 8) & 0xFF;    // 配置波特率高八位
    UART0_BAUD0 = USER_UART0_BAUD & 0xFF;           // 配置波特率低八位
    UART0_CON0 = UART_STOP_BIT(0x0) | UART_EN(0x1); // 8bit数据，1bit停止位
}
#endif // USE_MY_DEBUG // 打印串口配置

void main(void)
{
    // 看门狗默认打开, 复位时间2s
    // 关闭看门狗 (如需配置看门狗请查看“WDT\WDT_Reset”示例)

    /*
        ★ 第一件事：锁存"上次复位是不是看门狗咬的"。
        后面任何写 WDT_KEY 的操作（下面关狗的 0xDD、改预分频、喂狗的 0xAA）
        都可能把这个标记清掉，所以必须赶在它们之前读。
    */
    sys_guard_latch_reset_cause();

    // 关闭看门狗（真正的启动在 sys_guard_init() 里，配置见 sys_guard.h）
    WDT_KEY = WDT_KEY_VAL(0xDD);

    system_init();

    // 关闭HCK和HDA的调试功能
    WDT_KEY = 0x55; // 解除写保护
    // 清除这个寄存器的值，实现关闭HCK和HDA引脚的调试功能（解除映射）
    IO_MAP &= ~0x01;
    /*
        WDT_KEY = 0xBB：原厂 demo 里"关狗后写一个无效数据上锁"的惯用法（手册未定义 0xBB，
        实际上就是一个无效命令，写它不会锁住后续配置）。保留它不影响 sys_guard_init()：
        那里在写 WDT_CON 之前会重新写 0x55 解锁。
    */
    WDT_KEY = 0xBB;

#if USE_MY_DEBUG // 打印串口配置
    // 初始化打印

    main_debug_config();
    printf("sys reset\n");

#if 0
    // P01 配置为输出模式
    P0_MD0 &= ~(0x03 << 2);
    P0_MD0 |= 0x01 << 2;
    FOUT_S01 = GPIO_FOUT_AF_FUNC;
    P01 = 0;

    // P02 配置为输出模式
    P0_MD0 &= ~(0x03 << 4); // 清空对应的寄存器配置
    P0_MD0 |= 0x01 << 4;    // 输出模式
    FOUT_S02 = GPIO_FOUT_AF_FUNC;
    P02 = 0;

    // P05 配置为输出模式
    P0_MD1 &= ~(0x03 << 2);
    P0_MD1 |= 0x01 << 2;
    FOUT_S05 = GPIO_FOUT_AF_FUNC;
    P05 = 0;

    // P06 配置为输出模式
    P0_MD1 &= ~(0x03 << 4);
    P0_MD1 |= 0x01 << 4;
    FOUT_S06 = GPIO_FOUT_AF_FUNC;
    P06 = 0;

    // P21 配置为输出模式
    P2_MD0 &= ~(0x03 << 2);
    P2_MD0 |= 0x01 << 2; // 输出模式
    FOUT_S21 = GPIO_FOUT_AF_FUNC;
    P21 = 0;
#endif

#endif // 打印串口配置

#if 1
    adc_pin_config(); // 配置使用到adc的引脚
    adc_config();

    timer0_config(); // 配置定时器，默认关闭
    pwm_init();      // 配置pwm输出的引脚
    timer1_config();

    timer2_config();
    timer3_config(); // 要等adc完成初始化，再调用timer3的初始化

    rf_init(); // rf功能初始化
    fan_pin_config();
#endif

    pwm_duty_limit_knob = MAX_PWM_DUTY;
    pwm_duty_limit_fan = MAX_PWM_DUTY;
    pwm_duty_limit_temp = MAX_PWM_DUTY;
    pwm_duty_limit_engine = MAX_PWM_DUTY;

    // ===================================================================
    sys_guard_init(); // 启动看门狗（之后只有主循环和缓启动循环会喂狗）

#if SYS_GUARD_P02_ENABLE
    // P02 心跳输出：推挽输出，主循环每 500ms 翻转一次（主循环停了心跳就停）
    P0_MD0 &= ~(0x03 << 4);
    P0_MD0 |= (0x01 << 4);
    FOUT_S02 = GPIO_FOUT_AF_FUNC;
    P02 = 0;
#endif

    /*
        上一次复位前灯是什么状态？
            能读到（保持区有效）→ 跳过缓启动，直接恢复成复位前的亮度，避免"复位后黑一整段"
            读不到（真断电）    → 照常走开机缓启动
    */
    sys_retain_init();

#if USE_MY_DEBUG
    /* 串口打印：复位原因、WDT_CON 回读、保持区两槽原始内容、保持区 RAM 读写自检 */
    dbg_boot_report();
#endif

    if (sys_retain_is_valid()) {
#if USE_MY_DEBUG
        printf("path: RESTORE (从保持区恢复到上次亮度)\r\n");
#endif
        power_on_restore(0); // 保持区有效：精确恢复到复位前的亮度/开关状态
    } else if (sys_guard_check_reset_cause()) {
#if USE_MY_DEBUG
        printf("path: WDT-RESET (没记住状态，按旋钮上限点亮)\r\n");
#endif
        power_on_restore(1); // 看门狗复位但状态没记住：直接按旋钮上限点亮，不再黑一整段
    } else {
#if USE_MY_DEBUG
        printf("path: COLD-BOOT (走缓启动)\r\n");
#endif
        power_on_handle(); // 冷上电：正常走缓启动
    }
    // ===================================================================

    while (1) {
#if 1
        main_loop_cnt++; // 主循环圈数（串口打印用，看是否被干扰/打印拖慢）

        sys_guard_feed(); // 主循环还活着：喂狗 + 清心跳（停了就会被看门狗咬）

        knob_limit_update(); // 根据当前旋钮的挡位，限制能调节到的最大的pwm占空比

#if KNOB_TURN_ON_ENABLE
        /*
            拧旋钮 = 要开灯。
            灯被遥控器关掉之后 pwm_ch*_duty_request 是 0，而旋钮只管"上限"，0 乘任何上限还是 0，
            用户就会觉得"灯灭了以后旋钮完全没反应，只能重新上电"。这里一旦检测到旋钮被真的转动，
            就把被关掉的通道拉回满量程；实际亮度仍然由旋钮给出的上限决定。
        */
        if (knob_was_turned()) {
            SYS_ENTER_CRITICAL();
            if (0 == pwm_ch0_duty_request) {
                pwm_ch0_duty_request = MAX_PWM_DUTY;
            }
            if (0 == pwm_ch1_duty_request) {
                pwm_ch1_duty_request = MAX_PWM_DUTY;
            }
            SYS_EXIT_CRITICAL();
        }
#endif // KNOB_TURN_ON_ENABLE

        adc_temp_scan();         // 检测热敏电阻一端的电压值
        adc_fan_scan();          // 检测风扇的状态是否异常，并根据结果来限制pwm占空比
        adc_duty_limit_update(); // 设定到要调节到的脉宽 (设置adjust_duty)

        if (flag_rf_enable) // 如果使能了rf遥控器的功能
        {
            key_scan(&rf_key_param);
            rf_key_handle();
        }

        {
            u16 target_ch0;
            u16 target_ch1;

#if DEMO_BENCH_MODE
            /*
                demo 板（裸板）专用：四路模拟输入全悬空，读数全是噪声，会把保护动作全触发。
                这里在"保护模块都跑完、算目标之前"把四路限幅强制成满量程 ——
                adc.c / engine.c / knob.c 一行都不用改（发动机检测和时间片完全不动）。
            */
#if DEMO_BYPASS_KNOB_LIMIT
            pwm_duty_limit_knob = MAX_PWM_DUTY;
#endif
#if DEMO_BYPASS_TEMP_LIMIT
            pwm_duty_limit_temp = MAX_PWM_DUTY;
#endif
#if DEMO_BYPASS_FAN_LIMIT
            pwm_duty_limit_fan = MAX_PWM_DUTY;
#endif
#if DEMO_BYPASS_ENGINE_LIMIT
            pwm_duty_limit_engine = MAX_PWM_DUTY;
#endif
#endif // DEMO_BENCH_MODE

            // 如果 expect_adjust_pwm_channel_x_duty 有变化，可以在这里修改 adjust_pwm_channel_x_duty
            // 先算好再一次性写进去：TMR2 中断每 2ms 会读这两个变量
            target_ch0 = pwm_duty_target_get(pwm_ch0_duty_request);
            target_ch1 = pwm_duty_target_get(pwm_ch1_duty_request);

            SYS_ENTER_CRITICAL();
            pwm_ch0_duty_target = target_ch0;
            pwm_ch1_duty_target = target_ch1;
            SYS_EXIT_CRITICAL();
        }

        // 风扇控制：
        fan_update();

        /* 每秒一次的自检（范围校验 + 端口寄存器 + 重写中断使能），见 sys_guard_self_check() */
        if (flag_sys_second) {
            sys_retain_slot_t st;

            flag_sys_second = 0;
            sys_guard_self_check();

            /* 记住当前灯光状态：万一被看门狗咬、或受干扰复位，下次上电直接恢复到这儿，
               不用再走缓存启动（见 power_on_restore）。request 也要存，否则恢复的亮度会被
               主循环的 target = request x limit / MAX 覆盖掉。 */
            SYS_ENTER_CRITICAL(); // 这几路由 timer2 中断在改，u16 必须整块读
            st.duty0 = pwm_ch0_duty_now;
            st.duty1 = pwm_ch1_duty_now;
            st.request0 = pwm_ch0_duty_request;
            st.request1 = pwm_ch1_duty_request;
            SYS_EXIT_CRITICAL();

            st.lamp_on = (0 != pwm_ch0_duty_request) ? 1 : 0;
            sys_retain_save(&st);

            demo_fault_inject(); // 故障注入（DEMO_FAULT_INJECT=0 时是空函数）

#if USE_MY_DEBUG
            dbg_periodic_report(); // 每秒一行：旋钮/温度/风扇/发动机 + 守护计数
#endif
        }

#if SYS_GUARD_P02_ENABLE
        if (flag_sys_half_sec) { // P02 心跳：500ms 翻转一次（主循环停了，心跳就停）
            flag_sys_half_sec = 0;
            P02 = !P02;
        }
#endif
#endif
    }
}

/**
 * @}
 */

/************************************ END OF FILE *************************************/
