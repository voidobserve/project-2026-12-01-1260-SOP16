#include "timer0.h"

volatile u16 timer0_isr_cnt = 0; // 中断存活计数（串口打印用）

volatile bit flag_sys_second = 0;   // 1 秒节拍，给主循环做周期自检/自愈
volatile bit flag_sys_half_sec = 0; // 500ms 节拍，给 P02 心跳翻转用

/**
 * @brief 配置定时器TMR0，定时器默认关闭
 */
void timer0_config(void)
{
    __EnableIRQ(TMR0_IRQn); // 使能timer0中断
    IE_EA = 1;              // 使能总中断

#define PEROID_VAL (SYSCLK / 128 / 1000 - 1) // 周期值=系统时钟/分频/频率 - 1
    // 设置timer0的计数功能，配置一个频率为1kHz的中断
    TMR_ALLCON = TMR0_CNT_CLR(0x1);                        // 清除计数值
    TMR0_PRH = TMR_PERIOD_VAL_H((PEROID_VAL >> 8) & 0xFF); // 周期值
    TMR0_PRL = TMR_PERIOD_VAL_L((PEROID_VAL >> 0) & 0xFF);
    TMR0_CONH = TMR_PRD_PND(0x1) | TMR_PRD_IRQ_EN(0x1);                          // 计数等于周期时允许发生中断
    TMR0_CONL = TMR_SOURCE_SEL(0x7) | TMR_PRESCALE_SEL(0x7) | TMR_MODE_SEL(0x1); // 选择系统时钟，128分频，计数模式
}

// 定时器TMR0中断服务函数
void timer0_isr(void) interrupt TMR0_IRQn
{
    // 进入中断设置IP，不可删除
    __IRQnIPnPush(TMR0_IRQn);

    if (timer0_isr_cnt < 65535) {
        timer0_isr_cnt++; // 中断存活计数：干扰把使能位打掉时它会停
    }

    // ---------------- 用户函数处理 -------------------

    // 周期中断
    if (TMR0_CONH & TMR_PRD_PND(0x1)) {
        TMR0_CONH |= TMR_PRD_PND(0x1); // 清除pending

        flag_power_on_tick = 1; // 每 1ms 让缓启动累加一次（线性上升，见 power_on.c）

        sys_guard_tick(); // 守护：僵死检测（主循环 200ms 没心跳就把灯拉回能亮的状态）

        /* 1 秒节拍：给主循环做周期自检用（见 sys_guard_self_check） */
        {
            static u16 sys_ms_cnt = 0;
            sys_ms_cnt++;
            if (sys_ms_cnt >= 1000) {
                sys_ms_cnt = 0;
                flag_sys_second = 1;
            } else if (500 == sys_ms_cnt) {
                flag_sys_half_sec = 1; // P02 心跳：500ms 翻转一次
            }
        }

        if (rf_key_param.cur_scan_times < 255) {
            rf_key_param.cur_scan_times++; // 用于433遥控器按键扫描
        }

        { // rf对码功能计时，从 上电后 到 RF_LEARN_TIMES期间，使能对码功能
            static u16 rf_learn_cnt = 0;

            if (flag_rf_enable && rf_learn_step) {
                rf_learn_cnt++;
                if (rf_learn_cnt >= RF_LEARN_TIMES) {
                    rf_learn_cnt = 0;
                    rf_learn_step = 0;
                }
            } else {
                rf_learn_cnt = 0;
            }
        }

        { // 风扇状态检测，累计一段时间后更新状态
            static u16 fan_normal_cnt = 0;
            static u16 fan_err_cnt = 0;

            if (flag_fan_error) // 如果检测到了风扇异常
            {
                fan_err_cnt++;
                fan_normal_cnt = 0;

                if (fan_err_cnt >= FAN_SCAN_TIMES_WHEN_ERR) {
                    fan_err_cnt = 0;
                    adc_fan_state = FAN_STATUS_ERROR;
                }
            } else {
                fan_normal_cnt++;
                fan_err_cnt = 0;

                if (fan_normal_cnt >= FAN_SCAN_TIMES_WHEN_NORMAL) {
                    fan_normal_cnt = 0;
                    adc_fan_state = FAN_STATUS_NORMAL;
                }
            }
        } // 风扇状态检测，累计一段时间后更新状态
    }

    // 退出中断设置IP，不可删除
    __IRQnIPnPop(TMR0_IRQn);
}
