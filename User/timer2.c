#include "timer2.h"

volatile u16 timer2_isr_cnt = 0; // 中断存活计数（串口打印用）

/* ------------------- 433 解码的抗误码参数（E1） ------------------- */
#define RF_BIT_RATIO_MODE (1)                        // 1=比例判据（抗 HIRC 温漂/遥控器频偏）；0=回退到原来的固定分界
#define RF_BIT_MIN_TICKS  (8)                        // 一位"低+高"总宽的合理下限：旧合法最窄是 8 个计数（800us）
#define RF_BIT_MAX_TICKS  (26)                       // 上限：旧合法最宽是 25 个计数，各留 1 个余量；再宽基本是噪声
#define TIMER2_PEROID_VAL (SYSCLK / 128 / 10000 - 1) // 周期值=系统时钟/分频/频率 - 1

static volatile u16 pwm_add_cnt; // 用于控制pwm增加的时间计数
static volatile u16 pwm_sub_cnt; // 用于控制pwm递减的时间计数

volatile bit flag_pwm_duty_add = 0; // 标志位，pwm占空比递增时间到来
volatile bit flag_pwm_duty_sub = 0; // 标志位，pwm占空比递减时间到来

static volatile u16 pwm_change_cnt = 0; // 用于控制pwm变化的时间计数（用在旋钮调节的PWM占空比中）

void timer2_config(void)
{
    __EnableIRQ(TMR2_IRQn); // 使能timer2中断
    IE_EA = 1;              // 使能总中断

    // 设置timer2的计数功能，配置一个频率为 10 kHz的中断
    TMR_ALLCON = TMR2_CNT_CLR(0x1);                               // 清除计数值
    TMR2_PRH = TMR_PERIOD_VAL_H((TIMER2_PEROID_VAL >> 8) & 0xFF); // 周期值
    TMR2_PRL = TMR_PERIOD_VAL_L((TIMER2_PEROID_VAL >> 0) & 0xFF);
    TMR2_CONH = TMR_PRD_PND(0x1) | TMR_PRD_IRQ_EN(0x1);                          // 计数等于周期时允许发生中断
    TMR2_CONL = TMR_SOURCE_SEL(0x7) | TMR_PRESCALE_SEL(0x7) | TMR_MODE_SEL(0x1); // 选择系统时钟，128分频，计数模式
}

// 定时器 中断服务函数
void timer2_isr(void) interrupt TMR2_IRQn
{
    // 进入中断设置IP，不可删除
    __IRQnIPnPush(TMR2_IRQn);

    if (timer2_isr_cnt < 65535) {
        timer2_isr_cnt++; // 中断存活计数：干扰把使能位打掉时它会停
    }

    // ---------------- 用户函数处理 -------------------

    // 周期中断
    if (TMR2_CONH & TMR_PRD_PND(0x1)) // 约100us触发一次中断
    {
        TMR2_CONH |= TMR_PRD_PND(0x1); // 清除pending

        pwm_add_cnt++;
        pwm_sub_cnt++;
        pwm_change_cnt++;

        if (pwm_sub_cnt >= 13) // 1300us，1.3ms
        {
            pwm_sub_cnt = 0;
            flag_pwm_duty_sub = 1;
        }

        if (pwm_add_cnt >= 13) //
        {
            pwm_add_cnt = 0;
            flag_pwm_duty_add = 1;
        }

#if 1 // rf信号接收 （100us调用一次）
        {
            static volatile u8 rf_bit_cnt;     // RF信号接收的数据位计数值
            static volatile u32 rf_frame_buf;  // 定时器中断使用的接收缓冲区，避免直接覆盖全局的数据接收缓冲区
            static volatile u8 rf_recv_enable; // 是否使能接收的标志位，要接收到 5ms+ 的低电平才开始接收
            static volatile u8 rf_frame_done;  // 表示中断服务函数接收到了rf数据

            static volatile u8 rf_low_cnt;  // RF信号低电平计数值
            static volatile u8 rf_high_cnt; // RF信号高电平计数值

            // 在定时器 中扫描端口电平
            if (0 == RFIN_PIN) {
                // 如果RF接收引脚为低电平，记录低电平的持续时间
                if (rf_low_cnt < 255) { // 饱和：超长低电平别把 u8 计时器冲回绕
                    rf_low_cnt++;
                }

                /*
                    下面的判断条件是避免部分遥控器或接收模块只发送24位数据，最后不拉高电平的情况
                */
                if (rf_low_cnt >= 30 && rf_bit_cnt == 23) // 如果低电平大于3000us，并且已经接收了23位数据
                {
                    if (rf_high_cnt >= 6 && rf_high_cnt < 20) {
                        rf_frame_buf |= 0x01;
                    } else if (rf_high_cnt >= 1 && rf_high_cnt < 6) {
                    }

                    rf_frame_done = 1; // 接收完成标志位置一
                    rf_recv_enable = 0;
                }
            } else {
                if (rf_low_cnt > 0) {
                    // 如果之前接收到了低电平信号，现在遇到了高电平，判断是否接收完成了一位数据
                    if (rf_low_cnt > 50) {
                        // 如果低电平持续时间大于50 * 100us（5ms），准备下一次再读取有效信号
                        rf_frame_buf = 0; // 清除接收的数据帧
                        rf_bit_cnt = 0;   // 清除用来记录接收的数据位数

                        rf_recv_enable = 1;
                    } else if (rf_recv_enable && rf_low_cnt >= 1 && rf_high_cnt >= 1) {
                        /*
                            E1 比例判据：用这一位自己的"低+高"总宽做归一化。
                            原来位 0/1 的分界是死数（低电平 < 7 个计数判 1），而这些计数来自
                            HIRC 内部 RC —— 80 度温漂叠上遥控器频偏，就能让临界位翻；翻在键值那
                            4 位上时地址仍然匹配，于是被当成合法按键执行。总宽相除后，两边漂移抵消。
                        */
                        u16 bit_total = (u16)rf_low_cnt + (u16)rf_high_cnt;
                        u8 bit_is_one = 0;
                        u8 bit_ok = 0;

#if RF_BIT_RATIO_MODE
                        if (bit_total >= RF_BIT_MIN_TICKS && bit_total <= RF_BIT_MAX_TICKS) {
                            bit_ok = 1;
                            // 低电平占得更多就是位 0，高电平占得更多就是位 1
                            bit_is_one = ((u16)rf_low_cnt * 2 > bit_total) ? 0 : 1;
                        }
#else
                        if (rf_low_cnt >= 2 && rf_low_cnt < 7 && rf_high_cnt >= 6 && rf_high_cnt < 20) {
                            bit_ok = 1;
                            bit_is_one = 1;
                        } else if (rf_low_cnt >= 7 && rf_low_cnt < 20 && rf_high_cnt >= 1 && rf_high_cnt < 6) {
                            bit_ok = 1;
                            bit_is_one = 0;
                        }
#endif

                        if (bit_ok) {
                            if (bit_is_one) {
                                rf_frame_buf |= 0x01;
                            } else {
                                rf_frame_buf &= ~1;
                            }
                            rf_bit_cnt++;
                            if (rf_bit_cnt != 24) {
                                rf_frame_buf <<= 1; // 用于存放接收24位数据的变量左移一位
                            }
                        } else {
                            // 宽度不合理（噪声/干扰）：丢掉这一帧，等下一个同步头
                            rf_frame_buf = 0;
                            rf_bit_cnt = 0;
                            rf_recv_enable = 0;
                        }
                    } else {
                        // 如果低电平持续时间不符合0和1的判断条件，说明此时没有接收到信号
                        rf_frame_buf = 0;
                        rf_bit_cnt = 0;
                        rf_recv_enable = 0;
                    }

                    rf_low_cnt = 0; // 无论是否接收到一位数据，遇到高电平时，先清除之前的计数值
                    rf_high_cnt = 0;

                    if (24 == rf_bit_cnt) {
                        // 如果接收成了24位的数据
                        rf_frame_done = 1; // 接收完成标志位置一
                        rf_recv_enable = 0;
                    }
                } else {
                    // 如果接收到高电平后，低电平的计数为0

                    if (0 == rf_recv_enable) {
                        rf_frame_buf = 0;
                        rf_bit_cnt = 0;
                        rf_recv_enable = 0;
                    }
                }

                // 如果RF接收引脚为高电平，记录高电平的持续时间
                rf_high_cnt++;
            }

            if (rf_frame_done) //
            {
                rf_bit_cnt = 0;
                rf_frame_done = 0;
                rf_low_cnt = 0;
                rf_high_cnt = 0;

                {
                    // 现在改为只要收到新的数据，就覆盖rf_data
                    rf_raw = rf_frame_buf;
                    flag_rf_data_ready = 1;
                }
            }
        }
#endif // rf信号接收 （100us调用一次）

#if 1 // 调节PWM占空比
        // if (pwm_change_cnt >= 10) // 1000us,1ms
        // if (pwm_change_cnt >= 1) // 100us（用遥控器调节，在50%以上调节pwm占空比的时候，灯光会有抖动）
        // if (pwm_change_cnt >= 5) // 500us
        // if (pwm_change_cnt >= 10) // x * 100us （用遥控器调节到50%以下pwm占空比的时候，灯光会有抖动）
        if (pwm_change_cnt >= 20) // x * 100us （ 用遥控器调节时，灯光不会有抖动，样机最高功率为870W--加上风扇）
        // if (pwm_change_cnt >= 30) // x * 100us （用遥控器调节时，灯光不会有抖动，但是调节时间过长，感觉不跟手）
        {

            pwm_change_cnt = 0;

            if (0 == flag_power_on_busy) // 不处于开机缓启动，才使能PWM占空比调节
            {
                // =================================================================
                // pwm_channel_0                                               //
                // =================================================================
                if (pwm_ch0_duty_target > pwm_ch0_duty_now) {
                    pwm_ch0_duty_now++;
                } else if (pwm_ch0_duty_target < pwm_ch0_duty_now) {
                    pwm_ch0_duty_now--;
                }

                // =================================================================
                // pwm_channel_1                                               //
                // =================================================================
                if (pwm_ch1_duty_target > pwm_ch1_duty_now) {
                    pwm_ch1_duty_now++;
                } else if (pwm_ch1_duty_target < pwm_ch1_duty_now) {
                    pwm_ch1_duty_now--;
                }

                pwm_ch0_duty_set(pwm_ch0_duty_now);
                pwm_ch1_duty_set(pwm_ch1_duty_now);

                if (pwm_ch0_duty_now <= 0) {
                    // 小于某个值，直接输出0%占空比，关闭PWM输出，引脚配置为输出模式
                    pwm_ch0_disable();
                } else // 如果大于0
                {
                    pwm_ch0_enable();
                }

                if (pwm_ch1_duty_now <= 0) {
                    // 小于某个值，直接输出0%占空比，关闭PWM输出，引脚配置为输出模式
                    pwm_ch1_disable();
                } else // 如果大于0
                {
                    pwm_ch1_enable();
                }

            } // if (0 == flag_power_on_busy) // 不处于开机缓启动，才使能PWM占空比调节
        }
#endif // 调节PWM占空比
    }

    // 退出中断设置IP，不可删除
    __IRQnIPnPop(TMR2_IRQn);
}