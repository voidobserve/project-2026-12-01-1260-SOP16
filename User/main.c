/**
 ******************************************************************************
 * @file    main.c
 * @author  HUGE-IC Application Team
 * @version V1.0.0
 * @date    02-09-2022
 * @brief   Main program body
 ******************************************************************************
 * @attention
 *
 * <h2><center>&copy; COPYRIGHT 2021 HUGE-IC</center></h2>
 *
 * 版权说明后续补上
 *
 ******************************************************************************
 */

/* Includes ------------------------------------------------------------------*/
#include "user_config.h"
#include "include.h"
#include <stdio.h>

bit sys_ea_bak; // SYS_ENTER_CRITICAL()/SYS_EXIT_CRITICAL() 用的 EA 备份，见 user_config.h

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
    WDT_KEY = WDT_KEY_VAL(0xDD);

    system_init();

    // 关闭HCK和HDA的调试功能
    WDT_KEY = 0x55; // 解除写保护
    // 清除这个寄存器的值，实现关闭HCK和HDA引脚的调试功能（解除映射）
    IO_MAP &= ~0x01;
    WDT_KEY = 0xBB; // 写一个无效的数据，触发写保护

#if USE_MY_DEBUG // 打印串口配置
    // 初始化打印

    main_debug_config();
    printf("sys reset\n");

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
    // 开机缓启动：阻塞到两路占空比爬到当前上限（模块内部按 13ms 一步走曲线）
    power_on_handle();
    // ===================================================================

    while (1) {
#if 1
        knob_limit_update();     // 根据当前旋钮的挡位，限制能调节到的最大的pwm占空比
        adc_temp_scan();         // 检测热敏电阻一端的电压值
        adc_fan_scan();          // 检测风扇的状态是否异常，并根据结果来限制pwm占空比
        adc_duty_limit_update(); // 设定到要调节到的脉宽 (设置adjust_duty)

        if (flag_rf_enable) // 如果使能了rf遥控器的功能
        {
            key_scan(&rf_key_param);
            rf_key_handle();
        }

        {
            // 如果 expect_adjust_pwm_channel_x_duty 有变化，可以在这里修改 adjust_pwm_channel_x_duty
            // 先算好再一次性写进去：TMR2 中断每 2ms 会读这两个变量
            u16 target_ch0 = pwm_duty_target_get(pwm_ch0_duty_request);
            u16 target_ch1 = pwm_duty_target_get(pwm_ch1_duty_request);

            SYS_ENTER_CRITICAL();
            pwm_ch0_duty_target = target_ch0;
            pwm_ch1_duty_target = target_ch1;
            SYS_EXIT_CRITICAL();
        }

        // 风扇控制：
        fan_update();
#endif
    }
}

/**
 * @}
 */

/*************************** (C) COPYRIGHT 2022 HUGE-IC ***** END OF FILE *****/
