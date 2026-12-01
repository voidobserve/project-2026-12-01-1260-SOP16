#include "knob.h" // 旋钮调光头文件

volatile u16 pwm_duty_limit_knob = MAX_PWM_DUTY; // 存放经过旋钮限制之后的最大占空比（对所有pwm通道有效）

static bit flag_knob_moved = 0; // 本轮是否检测到旋钮被真的转动（主循环取走后清零）

// 旋钮是否被真的转动过（读一次就清零）
u8 knob_was_turned(void)
{
    if (flag_knob_moved) {
        flag_knob_moved = 0;
        return 1;
    }
    return 0;
}

// 根据旋钮，限制当前的最大占空比
// 会更新 pwm_duty_limit_knob 这个全局变量
void knob_limit_update(void)
{
    /*
        标志位，上一次限制的最大占空比是否为0，
        如果为0，需要等到检测的ad值超过 xx% 的位置再使能旋钮的功能，否则不使能
        相当于给关机和开机之间划一个较大的死区
    */
    static bit flag_knob_limit_zero = 0;
    static u16 adc_hist[KNOB_ADC_FILTER_NUM]; // 最近几次的原始采样值（滑动平均用）
    static u8 adc_hist_idx = 0;               // 滑动平均的写入位置
    static u8 knob_off_cnt = 0;               // 连续读到"最低位"的次数（关灯去抖）
    static u16 adc_last = 0;                  // 上一次滤波后的值，用来判断"旋钮动了没"

    u16 adc_raw_val; // adc_knob_raw 由adc中断更新
    u16 adc_sum = 0;
    u16 adc_val;
    u8 i;

    SYS_ENTER_CRITICAL(); // ADC 中断会改写它，u16 必须整块读
    adc_raw_val = adc_knob_raw;
    SYS_EXIT_CRITICAL();

    /*
        滑动平均：高温/干扰下 ADC 的噪声会明显变大，单点采样会让亮度一跳一跳，
        也会让下面"低于最低位就关灯"的判断被一个噪声点骗过去。
        4 点平均在 10ms 的扫描节奏下只滞后约 40ms，手感上看不出来。
    */
    adc_hist[adc_hist_idx] = adc_raw_val;
    adc_hist_idx++;
    if (adc_hist_idx >= KNOB_ADC_FILTER_NUM) {
        adc_hist_idx = 0;
    }
    for (i = 0; i < KNOB_ADC_FILTER_NUM; i++) {
        adc_sum += adc_hist[i];
    }
    adc_val = adc_sum / KNOB_ADC_FILTER_NUM;

    // 变化量超过阈值才算"旋钮被转动"，否则噪声也可能让主循环误以为有人在拧
    if (adc_val > (u16)(adc_last + KNOB_ADC_MOVE_THRESHOLD) || (u16)(adc_val + KNOB_ADC_MOVE_THRESHOLD) < adc_last) {
        flag_knob_moved = 1;
    }
    adc_last = adc_val;

    // 它闪灯可能是因为功率太低，也可能是检测脚的波动，导致单片机触发了频繁开灯关灯的操作
    // 方法1：试着加大调光那里的电容，提供一个缓冲
    // 方法2：单片机检测到关灯之后，再检测到旋钮调到 xx% 之后才开灯

    if (0 == flag_knob_limit_zero) // 如果上一次限制的最大占空比不是0，则正常地根据旋钮来限制最大占空比
    {
        // 下面条件语句块内的值和判断条件中的值不一样，不过影响不大
        // ad值是假设参考电压VCC为4.87V，计算得出
        if (adc_val <= KNOB_DIMMING_MIN_ADC_VAL) // MIN 0%  0.57V
        {
            /*
                关灯去抖：连续 KNOB_OFF_CONFIRM_TIMES 次都读到最低位以下，才真的把占空比关到 0。
                以前是单次采样就直接关灯，一个噪声点、或者高温下的一次漂移，就能把灯关死。
                还没确认的那几次不改 pwm_duty_limit_knob，所以亮度不会闪一下。
            */
            if (knob_off_cnt < KNOB_OFF_CONFIRM_TIMES) {
                knob_off_cnt++;
            }
            if (knob_off_cnt >= KNOB_OFF_CONFIRM_TIMES) {
                pwm_duty_limit_knob = 0;
            }
        } else if (adc_val <= KNOB_DIMMING_ADC_VAL_20_PERCENT) // 20% 1.52V /* 这里用5V作为参考电压 */
        {
            knob_off_cnt = 0;
            // 计算采集到的ad值所占20%对应的ad值的占比，再乘以 20%的占空比
            /*
                计算验证，这里的ad值如果只相差1，占空比的值也只相差1
            */
            // 旧版本这里最低只能调节到5%，现在让它能够调节到5%及以下:
            pwm_duty_limit_knob =
                ((u32)adc_val - KNOB_DIMMING_MIN_ADC_VAL) * MAX_PWM_DUTY * 2 / 10 / KNOB_DIMMING_ADC_VAL_20_PERCENT;
        } else if (adc_val <= KNOB_DIMMING_ADC_VAL_40_PERCENT) // 40% 2.79V /* 这里用5V作为参考电压 */
        {
            knob_off_cnt = 0;
            /*
                计算验证，这里的ad值如果只相差1，占空比的值也只相差1
            */
            pwm_duty_limit_knob = (u32)adc_val * MAX_PWM_DUTY * 4 / 10 / KNOB_DIMMING_ADC_VAL_40_PERCENT;
        } else if (adc_val <= KNOB_DIMMING_ADC_VAL_50_PERCENT) // 50% 3.46V /* 这里用5V作为参考电压 */
        {
            knob_off_cnt = 0;
            pwm_duty_limit_knob = (u32)adc_val * MAX_PWM_DUTY / 2 / KNOB_DIMMING_ADC_VAL_50_PERCENT;
        } else if (adc_val <= KNOB_DIMMING_ADC_VAL_60_PERCENT) // 60% 3.98V /* 这里用5V作为参考电压 */
        {
            knob_off_cnt = 0;
            pwm_duty_limit_knob = (u32)adc_val * MAX_PWM_DUTY * 6 / 10 / KNOB_DIMMING_ADC_VAL_60_PERCENT;
        } else if (adc_val <= KNOB_DIMMING_MAX_ADC_VAL) //
        {
            knob_off_cnt = 0;
            pwm_duty_limit_knob = (u32)adc_val * MAX_PWM_DUTY * 8 / 10 / KNOB_DIMMING_MAX_ADC_VAL;
        } else {
            knob_off_cnt = 0;
            pwm_duty_limit_knob = MAX_PWM_DUTY;
        }

        if (0 == pwm_duty_limit_knob) {
            flag_knob_limit_zero = 1;
        }
    } else // 如果上一次限制的最大占空比是0，则要等旋钮扭到一定位置再使能旋钮的功能
    {
        if (adc_val >= KNOB_ADC_VAL_RELIGHT) // 拧回来一点就恢复（原来要拧过 20% 才恢复，客户嫌太深）
        {
            flag_knob_limit_zero = 0;
            knob_off_cnt = 0;
        }
    }
}
