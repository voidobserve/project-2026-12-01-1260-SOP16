#include "user_config.h"
#include "engine.h"

/*
    滤波、判断电压是否有跳动，一段时间内电压浮动过大，
    所使用到的这些变量
*/
#define FILTER_BUFF_SIZE   32
#define FILTER_BUFF_2_SIZE 270             // 270 -- 对应 5.83ms 执行一次的函数 engine_pin9_scan，时间越短，数组需要加大
static volatile u16 engine_adc_max = 0;    // 存放一段时间内采集到的最大ad值
static volatile u16 engine_adc_min = 4096; // 存放一段时间内采集到的最小ad值
static volatile u8 engine_over_drive_cnt = 0;
#define OVER_DRIVE_RESTART_TIME (30)

static volatile u16 engine_filter_buf[FILTER_BUFF_SIZE] = {
    0xFFFF,
};

static volatile u16 engine_window_buf[FILTER_BUFF_2_SIZE]; // 用于滤波的数组
static volatile u16 engine_window_idx;                     // 用于记录滤波的数组下标

volatile bit flag_engine_scan; // 标志位，是否到时间去调用检测发动机功率的函数

/*
    电源电压低于170V-AC,启动低压保护，电源电压高于170V-AC，关闭低压保护
    温度正常，才会进入到这里
    注意，每次调用到该函数，应该在5.75ms左右，检测发动机功率不稳定的原理是检测频率，
    如果不在5.75ms附近，可能会导致检测不准确，检测不到发动机功率不稳定
*/
void engine_pin9_scan(void)
{
    static volatile u8 engine_filter_idx = 0;
    static volatile u8 flag_is_sub_power = 0;  // 标志位，是否要连续减功率（状态机）
    static volatile u8 flag_is_sub_power2 = 0; // 标志位，是否要连续减功率
    static volatile bit flag_is_add_power = 0; // 标志位，是否要连续增功率

    volatile u32 adc_pin_9_avg = 0;        // 存放平均值
    volatile u16 adc_val = adc_engine_raw; // adc_engine_raw 由adc中断更新

    if (engine_filter_buf[0] == 0xFFFF) // 如果是第一次检测，让数组内所有元素都变为第一次采集的数据，方便快速作出变化
    {
        u16 i = 0;
        for (; i < ARRAY_SIZE(engine_filter_buf); i++) {
            engine_filter_buf[i] = adc_val;
        }

        for (i = 0; i < ARRAY_SIZE(engine_window_buf); i++) {
            engine_window_buf[i] = adc_val;
        }
    } else {
        u16 temp = engine_filter_buf[engine_filter_idx];
        temp += adc_val;
        temp >>= 1;
        engine_filter_buf[engine_filter_idx] = temp;
        engine_filter_idx++;
        if (engine_filter_idx >= ARRAY_SIZE(engine_filter_buf)) {
            engine_filter_idx = 0;
        }
    }

    { // 取出数组内的数据，计算平均值
        u16 i = 0;
        for (; i < ARRAY_SIZE(engine_filter_buf); i++) {
            adc_pin_9_avg += engine_filter_buf[i];
        }

        adc_pin_9_avg >>= 5; // 相当于 /= 32
    } // 取出数组内的数据，计算平均值

    // 在前面滤波的基础上再进行一次滤波
    engine_window_buf[engine_window_idx] = adc_pin_9_avg;
    engine_window_idx++;
    if (engine_window_idx >= ARRAY_SIZE(engine_window_buf)) {
        engine_window_idx = 0;
    }

    {
        u16 i = 0;
        engine_adc_max = 0;
        engine_adc_min = 4096;
        for (; i < ARRAY_SIZE(engine_window_buf); i++) {
            if (engine_window_buf[i] > engine_adc_max) {
                engine_adc_max = engine_window_buf[i];
            }
            if (engine_window_buf[i] < engine_adc_min) {
                engine_adc_min = engine_window_buf[i];
            }
            if ((engine_adc_max - engine_adc_min) > ADC_OVER_DRIVE_VAL) { // 电压波动
                engine_over_drive_cnt = OVER_DRIVE_RESTART_TIME;
            } else {
                if (engine_over_drive_cnt)
                    engine_over_drive_cnt--;
            }
        }
    }

    // 本函数被调用的周期：历史上实测约 5.83ms（FILTER_BUFF_2_SIZE 的 270 就是按这个定的）。
    // 按现在 timer3 的节拍应是 10 x 935us ≈ 9.35ms，与 5.83ms 不一致，未上板核对。
    if (adc_pin_9_avg >= (ADC_VAL_170VAC + ADC_DEAD_ZONE_NEAR_170VAC) ||
        (flag_is_add_power && adc_pin_9_avg > (ADC_VAL_170VAC + ADC_DEAD_ZONE_NEAR_170VAC))) // 大于 170VAC
    {
        // 大于170VAC，恢复100%占空比，但是优先级比 "9脚电压检测到发送机功率不稳定，进而降功率" 低
        flag_is_sub_power = 0;
        flag_is_sub_power2 = 0;
        flag_is_add_power = 1;

        if (engine_over_drive_cnt == OVER_DRIVE_RESTART_TIME) // 9脚电压超过不稳定阈值对应的电压
        {
            engine_over_drive_cnt -= 1;
            if (pwm_duty_limit_engine > PWM_DUTY_50_PERCENT) {
                pwm_duty_limit_engine -= 1;
            }

            if (pwm_duty_limit_engine < PWM_DUTY_50_PERCENT) {
                pwm_duty_limit_engine = PWM_DUTY_50_PERCENT;
            }
        } else if (engine_over_drive_cnt == 0) {
            // 未满载 pwm++
            if (flag_pwm_duty_add) // pwm占空比递增时间到来
            {
                flag_pwm_duty_add = 0;
                if (pwm_duty_limit_engine < PWM_DUTY_100_PERCENT) {
                    pwm_duty_limit_engine++;
                }
            }
        }
    } else if (adc_pin_9_avg > (ADC_VAL_LOWER_THAN_170VAC) &&
               (adc_pin_9_avg <= (ADC_VAL_170VAC) || flag_is_sub_power == 4)) // 小于 170VAC
    {
        // 锁定最大的占空比为50%，并且给相应标志位置一
        if (flag_pwm_duty_sub) // pwm占空比递减时间到来
        {
            flag_pwm_duty_sub = 0;

            if (flag_is_sub_power < 4) {
                flag_is_sub_power++;
            }

            flag_is_sub_power2 = 0;
            flag_is_add_power = 0;

            if (pwm_duty_limit_engine > PWM_DUTY_50_PERCENT) {
                pwm_duty_limit_engine -= 2;
            } else if (pwm_duty_limit_engine < PWM_DUTY_50_PERCENT) {
                pwm_duty_limit_engine++;
            } else {
                pwm_duty_limit_engine = PWM_DUTY_50_PERCENT;
            }
        }
    } else if (adc_pin_9_avg <= (ADC_VAL_LOWER_THAN_170VAC) || (flag_is_sub_power2)) // 小于 170VAC
    {
        // 锁定最大的占空比为50%，并且给相应标志位置一
        if (flag_pwm_duty_sub) // pwm占空比递减时间到来
        {
            flag_pwm_duty_sub = 0;

            flag_is_sub_power2 = 1;
            flag_is_sub_power = 0;
            flag_is_add_power = 0;

            if (pwm_duty_limit_engine > PWM_DUTY_30_PERCENT) {
                pwm_duty_limit_engine -= 2;
            } else {
                pwm_duty_limit_engine = PWM_DUTY_30_PERCENT;
            }
        }
    }
}