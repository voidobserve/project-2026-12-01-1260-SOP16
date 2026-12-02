#include "pwm.h"
#include "timer0.h"

// 由温度限制的PWM占空比 （对所有PWM通道都生效，默认为最大占空比）
volatile u16 pwm_duty_limit_temp = MAX_PWM_DUTY;
// 由于发动机不稳定，而限制的可以调节到的占空比（对所有PWM通道都生效，默认为最大占空比）
volatile u16 pwm_duty_limit_engine = MAX_PWM_DUTY;
// 由于风扇异常，限制的可以调节到的最大占空比（对所有PWM通道都生效，默认为最大占空比）
volatile u16 pwm_duty_limit_fan = MAX_PWM_DUTY;

volatile u16
    pwm_ch0_duty_now; // 当前设置的、 pwm_channle_0 的占空比（只有遥控器指定要修改它的值或是定时器缓慢调节，才会被修改）
volatile u16 pwm_ch0_duty_request = MAX_PWM_DUTY; // 存放期望调节到的 pwm_channle_0 占空比
volatile u16 pwm_ch0_duty_target = MAX_PWM_DUTY;  // pwm_channle_0 要调整到的占空比

volatile u16 pwm_ch1_duty_now; // 当前设置的第二路PWM的占空比（只有遥控器指定要修改它的值或是定时器缓慢调节，才会被修改）
volatile u16 pwm_ch1_duty_request = MAX_PWM_DUTY; // 存放期望调节到的 pwm_channle_1 占空比
volatile u16 pwm_ch1_duty_target = MAX_PWM_DUTY;  // pwm_channle_1 要调整到的占空比

#define STMR0_PEROID_VAL (SYSCLK / 8000 - 1)
#define STMR1_PEROID_VAL (SYSCLK / 8000 - 1)
void pwm_init(void)
{
    STMR_CNTCLR |= STMR_0_CNT_CLR(0x1); // 清空计数值

    STMR0_PSC = STMR_PRESCALE_VAL(0x07);                        // 预分频
    STMR0_PRH = STMR_PRD_VAL_H((STMR0_PEROID_VAL >> 8) & 0xFF); // 周期值
    STMR0_PRL = STMR_PRD_VAL_L((STMR0_PEROID_VAL >> 0) & 0xFF);
    STMR0_CMPAH = STMR_CMPA_VAL_H(((0) >> 8) & 0xFF); // 比较值
    STMR0_CMPAL = STMR_CMPA_VAL_L(((0) >> 0) & 0xFF); // 比较值
    STMR_PWMVALA |= STMR_0_PWMVALA(0x1);

    STMR_CNTMD |= STMR_0_CNT_MODE(0x1); // 连续计数模式
    STMR_LOADEN |= STMR_0_LOAD_EN(0x1); // 自动装载使能
    STMR_CNTCLR |= STMR_0_CNT_CLR(0x1); //
    STMR_CNTEN |= STMR_0_CNT_EN(0x1);   // 使能
    STMR_PWMEN |= STMR_0_PWM_EN(0x1);   // PWM输出使能

    P1_MD1 &= ~GPIO_P16_MODE_SEL(0x03); // P16 14脚
    P1_MD1 |= GPIO_P16_MODE_SEL(0x01);
    P1_MD1 &= ~GPIO_P14_MODE_SEL(0x03); // P14 16脚
    P1_MD1 |= GPIO_P14_MODE_SEL(0x01);
    FOUT_S14 = GPIO_FOUT_AF_FUNC;      // AF功能输出
    P14 = 0;                           // 16 脚无功能，上电固定低电平（别再在别处写它）
    FOUT_S16 = GPIO_FOUT_STMR0_PWMOUT; // stmr0_pwmout

    // P15 15脚 作为第2路PWM输出
    STMR_CNTCLR |= STMR_1_CNT_CLR(0x1);                         // 清空计数值
    STMR1_PSC = STMR_PRESCALE_VAL(0x07);                        // 预分频
    STMR1_PRH = STMR_PRD_VAL_H((STMR1_PEROID_VAL >> 8) & 0xFF); // 周期值
    STMR1_PRL = STMR_PRD_VAL_L((STMR1_PEROID_VAL >> 0) & 0xFF);
    STMR1_CMPAH = STMR_CMPA_VAL_H(((0) >> 8) & 0xFF); // 比较值 (清空比较值)
    STMR1_CMPAL = STMR_CMPA_VAL_L(((0) >> 0) & 0xFF); // 比较值
    STMR_PWMVALA |= STMR_1_PWMVALA(0x1); // STMR1 PWM输出值 ( 0x1:计数CNT大于等于比较值A,PWM输出1,小于输出0 )

    STMR_CNTMD |= STMR_1_CNT_MODE(0x1); // 连续计数模式
    STMR_LOADEN |= STMR_1_LOAD_EN(0x1); // 自动装载使能
    STMR_CNTCLR |= STMR_1_CNT_CLR(0x1); //
    STMR_CNTEN |= STMR_1_CNT_EN(0x1);   // 使能
    STMR_PWMEN |= STMR_1_PWM_EN(0x1);   // PWM输出使能

#if USE_MY_TEST_PIN
    P0_MD1 &= ~GPIO_P05_MODE_SEL(0x03); // 用开发板上的 p05
    P0_MD1 |= GPIO_P05_MODE_SEL(0x01);  // 输出模式
    FOUT_S05 = GPIO_FOUT_STMR1_PWMOUT;  // 选择stmr1_pwmout
#else
    P1_MD1 &= ~GPIO_P15_MODE_SEL(0x03); // P15 15脚
    P1_MD1 |= GPIO_P15_MODE_SEL(0x01);  // 输出模式
    FOUT_S15 = GPIO_FOUT_STMR1_PWMOUT;  // 选择stmr1_pwmout
#endif //  #if USE_MY_TEST_PIN
}

// 设置通道0的占空比
void pwm_ch0_duty_set(u16 channel_duty)
{
    STMR0_CMPAH = STMR_CMPA_VAL_H(((channel_duty) >> 8) & 0xFF); // 比较值
    STMR0_CMPAL = STMR_CMPA_VAL_L(((channel_duty) >> 0) & 0xFF); // 比较值
    STMR_LOADEN |= STMR_0_LOAD_EN(0x1);                          // 自动装载使能
}

// 设置通道1的占空比
void pwm_ch1_duty_set(u16 channel_duty)
{
    STMR1_CMPAH = STMR_CMPA_VAL_H(((channel_duty) >> 8) & 0xFF); // 比较值
    STMR1_CMPAL = STMR_CMPA_VAL_L(((channel_duty) >> 0) & 0xFF); // 比较值
    STMR_LOADEN |= STMR_1_LOAD_EN(0x1);                          // 自动装载使能
}

/**
 * @brief 获取第一路PWM的运行状态
 *
 * @return u8 0--pwm关闭，1--pwm开启
 */
u8 pwm_ch0_status_get(void)
{
    if (STMR_PWMEN & 0x01) // 如果pwm0使能
    {
        return 1;
    } else // 如果pwm0未使能
    {
        return 0;
    }
}

/**
 * @brief 获取第二路PWM的运行状态
 *
 * @return u8 0--pwm关闭，1--pwm开启
 */
u8 pwm_ch1_status_get(void)
{
    if (STMR_PWMEN & (0x01 << 1)) // 如果pwm1使能
    {
        return 1;
    } else // 如果 pwm 未使能
    {
        return 0;
    }
}

void pwm_ch0_enable(void)
{
    // 要先使能PWM输出，在配置IO，否则在逻辑分析仪上看会有个缺口
    STMR_PWMEN |= 0x01;                // 使能PWM0的输出
    FOUT_S16 = GPIO_FOUT_STMR0_PWMOUT; // stmr0_pwmout
}

void pwm_ch0_disable(void)
{
    // 直接输出0%的占空比，可能会有些跳动，需要将对应的引脚配置回输出模式
    STMR_PWMEN &= ~0x01;          // 不使能PWM0的输出
    FOUT_S16 = GPIO_FOUT_AF_FUNC; //
    P16 = 1;                      // 高电平为关灯
}

void pwm_ch1_enable(void)
{
    // 要先使能PWM输出，在配置IO，否则在逻辑分析仪上看会有个缺口
    STMR_PWMEN |= 0x01 << 1; // 使能PWM1的输出

#if USE_MY_TEST_PIN
    FOUT_S05 = GPIO_FOUT_STMR1_PWMOUT; // stmr1_pwmout
#else
    FOUT_S15 = GPIO_FOUT_STMR1_PWMOUT; // stmr1_pwmout
#endif
}

void pwm_ch1_disable(void)
{
    // 直接输出0%的占空比，可能会有些跳动，需要将对应的引脚配置回输出模式
    STMR_PWMEN &= ~(0x01 << 1); // 不使能PWM1的输出

#if USE_MY_TEST_PIN
    FOUT_S05 = GPIO_FOUT_AF_FUNC; //;
    P05 = 1;                      // 高电平为关灯
#else
    FOUT_S15 = GPIO_FOUT_AF_FUNC; //
    P15 = 1;                      // 高电平为关灯
#endif
}

/**
 * @brief 根据传参，加上线控调光的限制、温度过热限制、风扇工作异常限制，
 *          计算最终的目标占空比（对所有pwm通道都有效）
 *
 * @attention 如果反复调用 adjust_pwm_channel_x_duty = pwm_duty_target_get(adjust_pwm_channel_x_duty);
 *              会导致 adjust_pwm_channel_x_duty 越来越小
 *
 * @param pwm_adjust_duty 传入的目标占空比（非最终的目标占空比） expect_adjust_pwm_channel_x_duty
 *
 * @return u16 最终的目标占空比
 */
u16 pwm_duty_target_get(u16 pwm_adjust_duty)
{
    // 存放函数的返回值 -- 最终的目标占空比
    // 根据设定的目标占空比，更新经过旋钮限制之后的目标占空比：
    u16 tmp_pwm_duty =
        (u32)pwm_adjust_duty * pwm_duty_limit_knob / MAX_PWM_DUTY; // pwm_adjust_duty * 旋钮限制的占空比系数

    // 温度、发动机异常功率不稳定、风扇异常，都是强制限定占空比

    // 判断经过旋钮限制之后的占空比 会不会 大于 温度过热之后限制的占空比
    if (tmp_pwm_duty >= pwm_duty_limit_temp) {
        tmp_pwm_duty = pwm_duty_limit_temp;
    }

    // 如果限制之后的占空比 大于 由于发动机不稳定而限制的、可以调节的最大占空比
    if (tmp_pwm_duty >= pwm_duty_limit_engine) {
        tmp_pwm_duty = pwm_duty_limit_engine;
    }

    // 如果限制之后的占空比 大于 由于风扇异常，限制的可以调节到的最大占空比
    if (tmp_pwm_duty >= pwm_duty_limit_fan) {
        tmp_pwm_duty = pwm_duty_limit_fan;
    }

    return tmp_pwm_duty; // 返回经过线控调光限制之后的、最终的目标占空比
}

/*
    端口与外设寄存器自检（每秒调用一次）

    干扰完全可能把 PWM 输出脚的模式、复用功能、或者 PWM 使能位打坏 ——
    一旦坏了，表现就是"灯灭了、而且怎么调都不亮，只能重新上电"。
    这里先读回比对，只有真的不对才重写，避免每秒无谓写寄存器带来毛刺。
*/
volatile u8 pwm_fix_mask = 0; // 自检每次修了哪几处（位图），串口打印用

u8 pwm_pin_state_check(void)
{
    u16 d0;
    u16 d1;
    u8 fix = 0;

    /*
        自检修复位图：哪一处被改坏过、被修回来，就在对应位置 1。
        串口每秒打印一次，用来定位"到底哪一项和驱动实际状态对不上"。
            bit0=P16 模式  bit1=FOUT_S16  bit2=P15 模式  bit3=FOUT_S15
            bit4=P14 模式  bit5=FOUT_S14  bit6=P14 电平  bit7=PWM 使能位
    */
    pwm_fix_mask = 0;

    /* 整块读当前占空比：这两路由 timer2 的中断在改，非原子读会读到撕裂值 */
    SYS_ENTER_CRITICAL();
    d0 = pwm_ch0_duty_now;
    d1 = pwm_ch1_duty_now;
    SYS_EXIT_CRITICAL();

    /*
        注意：占空比为 0 时通道是被**故意**关掉的（timer2 会调 pwm_chx_disable()：
        FOUT 切回 AF、引脚输出高电平关灯）。这种情况下不能按"PWM 输出"去比对，
        否则自检会和驱动每秒钟对着干一次 —— 所以下面所有检查都以 d0/d1 != 0 为前提。
    */
    if (0 != d0) {
        /* ch0 输出脚 P16（14 脚）：输出模式 + STMR0 PWM 输出功能 */
        if ((P1_MD1 & GPIO_P16_MODE_SEL(0x03)) != GPIO_P16_MODE_SEL(0x01)) {
            P1_MD1 = (P1_MD1 & ~GPIO_P16_MODE_SEL(0x03)) | GPIO_P16_MODE_SEL(0x01);
            fix++;
            pwm_fix_mask |= 0x01;
        }
        if (GPIO_FOUT_STMR0_PWMOUT != FOUT_S16) {
            FOUT_S16 = GPIO_FOUT_STMR0_PWMOUT;
            fix++;
            pwm_fix_mask |= 0x02;
        }
    }

    if (0 != d1) {
        /* ch1 输出脚 P15（15 脚）：输出模式 + STMR1 PWM 输出功能 */
        if ((P1_MD1 & GPIO_P15_MODE_SEL(0x03)) != GPIO_P15_MODE_SEL(0x01)) {
            P1_MD1 = (P1_MD1 & ~GPIO_P15_MODE_SEL(0x03)) | GPIO_P15_MODE_SEL(0x01);
            fix++;
            pwm_fix_mask |= 0x04;
        }
        if (GPIO_FOUT_STMR1_PWMOUT != FOUT_S15) {
            FOUT_S15 = GPIO_FOUT_STMR1_PWMOUT;
            fix++;
            pwm_fix_mask |= 0x08;
        }
    }

    /* P14（16 脚）：无功能，固定输出低电平（与占空比无关，始终检查） */
    if ((P1_MD1 & GPIO_P14_MODE_SEL(0x03)) != GPIO_P14_MODE_SEL(0x01)) {
        P1_MD1 = (P1_MD1 & ~GPIO_P14_MODE_SEL(0x03)) | GPIO_P14_MODE_SEL(0x01);
        fix++;
        pwm_fix_mask |= 0x10;
    }
    if (GPIO_FOUT_AF_FUNC != FOUT_S14) {
        FOUT_S14 = GPIO_FOUT_AF_FUNC;
        fix++;
        pwm_fix_mask |= 0x20;
    }
    if (0 != P14) {
        P14 = 0;
        fix++;
        pwm_fix_mask |= 0x40;
    }

    /* PWM 使能位：也只在有占空比时才要求使能 */
    if (0 != d0) {
        if (0 == (STMR_CNTEN & STMR_0_CNT_EN(0x1))) {
            STMR_CNTEN |= STMR_0_CNT_EN(0x1);
            fix++;
            pwm_fix_mask |= 0x80;
        }
        if (0 == (STMR_PWMEN & STMR_0_PWM_EN(0x1))) {
            STMR_PWMEN |= STMR_0_PWM_EN(0x1);
            fix++;
            pwm_fix_mask |= 0x80;
        }
    }
    if (0 != d1) {
        if (0 == (STMR_CNTEN & STMR_1_CNT_EN(0x1))) {
            STMR_CNTEN |= STMR_1_CNT_EN(0x1);
            fix++;
            pwm_fix_mask |= 0x80;
        }
        if (0 == (STMR_PWMEN & STMR_1_PWM_EN(0x1))) {
            STMR_PWMEN |= STMR_1_PWM_EN(0x1);
            fix++;
            pwm_fix_mask |= 0x80;
        }
    }

    /* 比较寄存器也可能被打坏：把刚才读到的快照再写一遍（本来 timer2 每 2ms 也写） */
    pwm_ch0_duty_set(d0);
    pwm_ch1_duty_set(d1);

    return fix; // 本次修了几处（0 = 寄存器都正常）
}
