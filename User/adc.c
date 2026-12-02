#include "adc.h"
#include "user_config.h"

// 存放温度状态的变量
volatile u8 adc_temp_state = TEMP_NORMAL;

volatile u16 adc_engine_raw; // 存放 从发动机一侧 采集到的ad值
volatile u16 adc_knob_raw;   // 存放 从旋钮一侧 采集到的ad值
volatile u16 adc_temp_raw;   // 存放 从热敏电阻一侧 采集到的ad值
volatile u16 adc_fan_raw;    // 存放 检测风扇一侧 采集到的ad值

volatile bit flag_fan_error = 0;               // 标志位，由定时器扫描并累计时间，表示当前风扇是否异常
volatile u8 adc_fan_state = FAN_STATUS_NORMAL; // 当前风扇状态

volatile u8 adc_state = ADC_STATUS_NONE; // 状态机，表示当前adc的状态

// adc相关的引脚配置
void adc_pin_config(void)
{
    // P30--8脚配置为模拟输入模式
    P3_MD0 |= GPIO_P30_MODE_SEL(0x3);

    // P27--9脚配置为模拟输入模式
    P2_MD1 |= GPIO_P27_MODE_SEL(0x3);

    // P31--7脚配置为模拟输入模式
    P3_PU &= ~(0x01 << 1); // 关闭上拉
    P3_PD &= ~(0x01 << 1); // 关闭下拉
    P3_MD0 |= GPIO_P31_MODE_SEL(0x3);

    // P13 -- 芯片的1脚，配置为模拟输入模式
    P1_PU &= ~(0x01 << 3);             // 关闭上拉
    P1_PD &= ~(0x01 << 3);             // 关闭下拉
    P1_MD0 |= GPIO_P13_MODE_SEL(0x03); // 模拟IO工作模式
}

void adc_config(void)
{
    __EnableIRQ(ADC_IRQn);    // 使能ADC中断
    IE_EA = 1;                // 使能总中断
    ADC_CFG1 |= (0x0F << 3) | // ADC时钟分频为16分频，为系统时钟/16
                (0x01 << 0);  // ADC0 通道中断使能
    delay_ms(1);              // 等待adc稳定
}

void adc_channel_select(u8 adc_sel_pin)
{
    __EnableIRQ(ADC_IRQn); // 使能ADC中断
    IE_EA = 1;             // 使能总中断

    switch (adc_sel_pin) {
    case ADC_SEL_PIN_ENGINE: {
        // ADC配置
        ADC_ACON1 &= ~(ADC_VREF_SEL(0x7) | ADC_EXREF_SEL(0x01)); // 关闭外部参考电压
        ADC_ACON1 |= ADC_VREF_SEL(0x5) |                         // 选择内部参考电压 4.2V (用户手册说未校准)
                     ADC_TEN_SEL(0x3);                           /* 关闭测试信号 */
        ADC_ACON0 = ADC_CMP_EN(0x1) |                            // 打开ADC中的CMP使能信号
                    ADC_BIAS_EN(0x1) |                           // 打开ADC偏置电流能使信号
                    ADC_BIAS_SEL(0x1);                           // 偏置电流：1x
        ADC_CHS0 = ADC_ANALOG_CHAN(0x17) |                       // 选则引脚对应的通道（0x17--P27）
                   ADC_EXT_SEL(0x0);                             // 选择外部通道
    } break;

    case ADC_SEL_PIN_KNOB: {
        ADC_ACON1 &= ~(ADC_VREF_SEL(0x7)); // 关闭外部参考电压、清除选择的参考电压
        ADC_ACON1 |= ADC_VREF_SEL(0x6) |   // 选择内部参考电压VCCA
                     ADC_TEN_SEL(0x3);     // 关闭测试信号
        ADC_ACON0 = ADC_CMP_EN(0x1) |      // 打开ADC中的CMP使能信号
                    ADC_BIAS_EN(0x1) |     // 打开ADC偏置电流能使信号
                    ADC_BIAS_SEL(0x1);     // 偏置电流：1x
        ADC_CHS0 = ADC_ANALOG_CHAN(0x19) | // 选则引脚对应的通道（0x19--P31）
                   ADC_EXT_SEL(0x0);       // 选择外部通道
    } break;

    case ADC_SEL_PIN_TEMP: {
        ADC_ACON1 &= ~(ADC_VREF_SEL(0x7) | ADC_EXREF_SEL(0) | ADC_INREF_SEL(0)); // 关闭外部参考电压
        ADC_ACON1 |= ADC_VREF_SEL(0x6) |                                         // 选择内部参考电压VCCA
                     ADC_TEN_SEL(0x3);                                           // 关闭测试信号
        ADC_ACON0 = ADC_CMP_EN(0x1) |                                            // 打开ADC中的CMP使能信号
                    ADC_BIAS_EN(0x1) |                                           // 打开ADC偏置电流能使信号
                    ADC_BIAS_SEL(0x1);                                           // 偏置电流：1x

        ADC_CHS0 = ADC_ANALOG_CHAN(0x18) | // 选则引脚对应的通道（0x18--P30）
                   ADC_EXT_SEL(0x0);       // 选择外部通道
    } break;

    case ADC_SEL_PIN_FAN: {
        ADC_ACON1 &= ~(ADC_VREF_SEL(0x7) | ADC_EXREF_SEL(0x01) |
                       ADC_INREF_SEL(0)); // 关闭外部参考电压，不选择外部参考，清除选择的参考电压
        ADC_ACON1 |= ADC_VREF_SEL(0x6) |  // 选择内部参考电压VCCA
                     ADC_TEN_SEL(0x3);    // 关闭测试信号
        ADC_ACON0 = ADC_CMP_EN(0x1) |     // 打开ADC中的CMP使能信号
                    ADC_BIAS_EN(0x1) |    // 打开ADC偏置电流能使信号
                    ADC_BIAS_SEL(0x1);    // 偏置电流：1x

        ADC_CHS0 = ADC_ANALOG_CHAN(0x0B) | // 选则引脚对应的通道（0x0B--P13）
                   ADC_EXT_SEL(0x0);       // 选择外部通道
    } break;

    default:
        break;
    }

    ADC_CFG0 |= ADC_CHAN0_EN(0x1) | // 使能通道0
                ADC_EN(0x1);        // 使能adc
}

/* ------------------------- 高温/抗干扰加固 ------------------------- */
#define ADC_SLOW_CH_FILTER_NUM (4) // 温度、风扇通道的滑动平均点数（4 次扫描约 1 秒窗口）
/* mV 门限 -> AD 码值门限：与原来的 code*12/10 互为逆运算，且是编译期常量 */
#define ADC_SLOW_CH_UNMEASURED (0xFFFF) // 尚未测到有效值（ADC 上电后约 9.35ms 内 raw 还是 0）
#define ADC_MV_TO_CODE(mv)     ((u16)((u32)(mv) * 10UL / 12UL))

/*
    温度通道：4 点平均
    高温下 ADC 噪声明显变大，单点采样容易误触发降功率；热惯性是分钟级，1 秒窗口绰绰有余。
    第一次调用时用当前值铺满历史，避免"历史全是 0 -> 平均偏低 -> 被误判成高温"。
*/
static u16 temp_code_filtered(void)
{
    static u16 hist[ADC_SLOW_CH_FILTER_NUM];
    static u8 idx = 0;
    static bit inited = 0;
    u16 v;
    u16 sum = 0;
    u8 i;

    SYS_ENTER_CRITICAL(); // ADC 中断会改写它，u16 必须整块读
    v = adc_temp_raw;
    SYS_EXIT_CRITICAL();

    if (0 == inited) {
        for (i = 0; i < ADC_SLOW_CH_FILTER_NUM; i++) {
            hist[i] = v;
        }
        inited = 1;
        return v;
    }

    hist[idx] = v;
    idx++;
    if (idx >= ADC_SLOW_CH_FILTER_NUM) {
        idx = 0;
    }
    for (i = 0; i < ADC_SLOW_CH_FILTER_NUM; i++) {
        sum += hist[i];
    }
    return sum / ADC_SLOW_CH_FILTER_NUM;
}

/* 风扇通道：同样的 4 点平均（风扇状态本来就要多拍确认，这里只把单点毛刺滤掉） */
static u16 fan_code_filtered(void)
{
    static u16 hist[ADC_SLOW_CH_FILTER_NUM];
    static u8 idx = 0;
    static bit inited = 0;
    u16 v;
    u16 sum = 0;
    u8 i;

    SYS_ENTER_CRITICAL();
    v = adc_fan_raw;
    SYS_EXIT_CRITICAL();

    if (0 == inited) {
        for (i = 0; i < ADC_SLOW_CH_FILTER_NUM; i++) {
            hist[i] = v;
        }
        inited = 1;
        return v;
    }

    hist[idx] = v;
    idx++;
    if (idx >= ADC_SLOW_CH_FILTER_NUM) {
        idx = 0;
    }
    for (i = 0; i < ADC_SLOW_CH_FILTER_NUM; i++) {
        sum += hist[i];
    }
    return sum / ADC_SLOW_CH_FILTER_NUM;
}
// 温度检测功能
void adc_temp_scan(void)
{
    u16 temp_code; // 热敏电阻分压后的 AD 原始码（已 4 点平均）
                   // 直接用码值比较，不再换算成 mV：省掉运行时的 32 位乘除，也不吃舍入误差

    // 如果已经超过75摄氏度且超过5min，不用再检测8脚的电压，等待用户排查原因，再重启（重新上电）
    if (TEMP_75_5_MIN == adc_temp_state) {
        return;
    }

    {
        // 调用该函数一定次数之后，才进行温度检测，缩短主循环的执行周期
        static volatile u8 cnt = 0;
        cnt++;
        if (cnt < 100) {
            return;
        }

        cnt = 0;
    }

    temp_code = temp_code_filtered(); // 得到热敏电阻上的 AD 码（已滤波）

    // 如果之前的温度为正常，检测是否超过75摄氏度（±5摄氏度）
    if (TEMP_NORMAL == adc_temp_state) {
        // 如果检测到温度大于75摄氏度（测得的电压值要小于75摄氏度对应的电压值）
        static volatile u8 cnt = 0;
        if (temp_code <
            ADC_MV_TO_CODE(VOLTAGE_TEMP_75)) // 如果检测到温度大于75摄氏度（测得的电压值要小于75摄氏度对应的电压值）
        {
            cnt++;
        } else {
            cnt = 0;
        }

        if (cnt >= 10) {
            cnt = 0;
            adc_temp_state = TEMP_75; // 状态标志设置为超过75摄氏度   USER_TO_DO  在测试时会屏蔽掉
        } else {
            adc_temp_state = TEMP_NORMAL;
        }

        return; // 函数返回，让调节占空比的函数先进行调节
    } else if (TEMP_75 == adc_temp_state) {
        // 如果之前的温度超过75摄氏度
        static bit tmr1_is_open = 0;

        if (0 == tmr1_is_open) {
            tmr1_is_open = 1;
            timer1_tick_cnt = 0;
            timer1_enable(); // 打开定时器，开始记录是否大于75摄氏度且超过一定时间
        }

        // 如果超过75摄氏度并且过了5min，再检测温度是否超过75摄氏度
        if (timer1_tick_cnt >= (u32)TMR1_CNT_5_MINUTES) {
            static volatile u8 cnt = 0;

            if (temp_code <
                ADC_MV_TO_CODE(VOLTAGE_TEMP_75)) // 如果检测到温度大于75摄氏度（测得的电压值要小于75摄氏度对应的电压值）
            {
                cnt++;
            } else {
                cnt = 0;
            }

            if (cnt >= 10) {
                cnt = 0;
                adc_temp_state = TEMP_75_5_MIN; // 状态标志设置为超过75摄氏度且超过5min
                timer1_disable();               // 关闭定时器
                timer1_tick_cnt = 0;            // 清空时间计数值
                tmr1_is_open = 0;
            } else {
                adc_temp_state = TEMP_75;
            }

            return;
        }
    }
}

// 根据温度（电压值扫描）或9脚的状态来设定占空比
void adc_duty_limit_update(void)
{
    // 如果温度正常，根据9脚的状态来调节PWM占空比
    if (TEMP_NORMAL == adc_temp_state) {
        if (flag_engine_scan) {
            flag_engine_scan = 0;
            engine_pin9_scan();
        }
    } else if (TEMP_75 == adc_temp_state) {
        pwm_duty_limit_temp = PWM_DUTY_50_PERCENT; // 将pwm占空比限制到最大占空比的 50%
    } else if (TEMP_75_5_MIN == adc_temp_state) {
        pwm_duty_limit_temp = PWM_DUTY_25_PERCENT; // 将pwm占空比限制到最大占空比的 25%
    }
}

void adc_fan_scan(void)
{
    u16 adc_val; // 1 脚风扇检测的 AD 码（已 4 点平均）

    adc_val = fan_code_filtered();

    /*
        1脚电压低于4.3V时，14，15脚输出25%占空比，
        1脚电压高于4.5V时，14，15脚输出100%占空比
    */
    if (FAN_STATUS_NORMAL == adc_fan_state) {
        if (adc_val <= ADC_VAL_WHEN_FAN_ERR) {
            flag_fan_error = 1; // 表示风扇异常，让定时器累计时间
        } else {
            // 风扇正常时，只要有一次ad值不满足异常的条件，便认为它是正常工作
            flag_fan_error = 0;
        }

        // 风扇正常工作，pwm正常输出
        pwm_duty_limit_fan = PWM_DUTY_100_PERCENT;
    } else // FAN_STATUS_ERROR == adc_fan_state
    {
        // 风扇异常时，检测到的ad值要与【风扇异常时对应的ad值】相隔一个死区，才认为风扇恢复正常
        if (adc_val >= ADC_VAL_WHEN_FAN_NORMAL) {
            flag_fan_error = 0; // 表示风扇正常
        }

        // 风扇工作异常，限制pwm输出，占空比不超过25%
        pwm_duty_limit_fan = PWM_DUTY_25_PERCENT;
    }
}

void adc_isr(void) interrupt ADC_IRQn
{
    // 进入中断设置IP，不可删除
    __IRQnIPnPush(ADC_IRQn);

    // ---------------- 用户函数处理 -------------------

    if (ADC_STA & ADC_CHAN0_DONE(0x01)) {
        volatile u16 adc_val = (ADC_DATAH0 << 4) | (ADC_DATAL0 >> 4); // 先接收ad值
        ADC_STA |= ADC_CHAN0_DONE(0x01);                              // 清除ADC0转换完成标志位

        if (ADC_STATUS_SEL_ENGINE == adc_state) {
            // 更新发动机检测一端的ad值

            static u8 i = 0; // adc采集次数的计数
            static volatile u32 adc_sum = 0;
            static volatile u16 adc_max = 0;
            static volatile u16 adc_min = 0xFFFF;

            if (i < 20) {
                i++;

                if (i >= 2) // 丢弃前两次采样值
                {
                    if (adc_val > adc_max)
                        adc_max = adc_val; // 最大
                    if (adc_val < adc_min)
                        adc_min = adc_val; // 最小
                    adc_sum += adc_val;
                }

                if (i < 20)
                    ADC_CFG0 |= 0x01 << 0; // 开启adc0转换
            }

            if (i >= 20) {
                adc_engine_raw = (adc_sum >> 4); // 除以16，取平均值
                adc_state = ADC_STATUS_SEL_ENGINE_DONE;

                // 重新初始化使用到的变量：
                i = 0;
                adc_max = 0;
                adc_min = 0xFFFF;
                adc_sum = 0;
            }
        } else if (ADC_STATUS_SEL_KNOB == adc_state) {
            // 更新旋钮检测一端的ad值
            adc_knob_raw = adc_val;
        } else if (ADC_STATUS_SEL_GET_TEMP == adc_state) {
            // 更新热敏电阻检测一端的ad值
            adc_temp_raw = adc_val;
        } else if (ADC_STATUS_SEL_FAN_DETECT == adc_state) {
            // 更新风扇检测一端的ad值
            adc_fan_raw = adc_val;
        }
    }

    // 退出中断设置IP，不可删除
    __IRQnIPnPop(ADC_IRQn);
}
