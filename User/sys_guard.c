#include "sys_guard.h"
#include "user_config.h"

volatile u16 sys_guard_hb_ms = 0;   // 距离上次喂心跳过去了多少 ms
volatile u8 sys_guard_hang_cnt = 0; // 累计检测到多少次"僵死"

/* 上次复位是不是看门狗咬的。必须在第一次喂狗（0xAA 会清掉这个标记）之前读，
   所以放在 sys_guard_init() 里读、这里只返回结果。 */
static u8 sys_guard_wdt_reset_flag = 0;

/* 自愈动作计数（给串口打印用，证明"干扰发生了没有、自愈跑了没有"） */
volatile u8 sg_port_fix_cnt = 0; // 端口/外设寄存器被改坏并修回来的次数
volatile u8 sg_clamp_cnt = 0;    // 变量越界被钳位的次数
volatile u8 sg_ea_lost_cnt = 0;  // 在主循环里发现总中断被关掉的次数

/*
    锁存"上次复位是不是看门狗咬的"。

    ★ 必须在 main() 的第一句调用 —— 任何写 WDT_KEY 的操作（包括关狗的 0xDD、
      改预分频的整字节写 WDT_CON、喂狗的 0xAA）都可能把这个标记清掉。
      调用多次是安全的（只锁存一次）。
*/
void sys_guard_latch_reset_cause(void)
{
    static bit latched = 0;

    if (latched) {
        return;
    }
#if SYS_GUARD_WDT_ENABLE
    sys_guard_wdt_reset_flag = (0 != (WDT_CON & WDT_OVER_FLAG(0x01))) ? 1 : 0;
#else
    sys_guard_wdt_reset_flag = 0;
#endif
    latched = 1;
}

u8 sys_guard_check_reset_cause(void)
{
    return sys_guard_wdt_reset_flag;
}

void sys_guard_init(void)
{
    /* 兜底：万一 main 忘了第一句调用，这里再锁存一次（此时可能已被 0xDD 清掉，但聊胜于无） */
    sys_guard_latch_reset_cause();

#if SYS_GUARD_WDT_ENABLE
    /*
        配置顺序按原厂手册：先写 0x55 才允许改预分频，再写 CON，最后写 0xCC 启动。
        WDT 的时钟是独立的 32K，不是 HIRC，所以温漂/主时钟跑飞都不影响它。
    */
    WDT_KEY = WDT_KEY_VAL(0x55);                        // 允许访问/设置预分频
    WDT_CON = WDT_PRESCALE_SEL(SYS_GUARD_WDT_PRESCALE); // 只设分频，中断功能保持关闭(=复位功能)
    WDT_KEY = WDT_KEY_VAL(0xAA);                        // 先喂一次，清掉 pending
    WDT_KEY = WDT_KEY_VAL(0xCC);                        // 启动看门狗
#endif
    sys_guard_hb_ms = 0;
}

void sys_guard_feed(void)
{
#if (DEMO_BENCH_MODE && DEMO_FAULT_INJECT)
    if (0 == demo_fi_feed_enable) {
        return; // 故障注入 kind=3：故意不喂狗，等着被咬
    }
#endif

    sys_guard_hb_ms = 0; // 主循环还活着
#if SYS_GUARD_WDT_ENABLE
    WDT_KEY = WDT_KEY_VAL(0xAA); // 喂狗并清 pending
#endif
}

void sys_guard_tick(void)
{
    if (sys_guard_hb_ms < SYS_GUARD_HANG_MS) {
        sys_guard_hb_ms++;
        return;
    }

    /* 主循环已经 SYS_GUARD_HANG_MS 没来喂心跳了，认为它僵死 */
    sys_guard_hb_ms = 0;
    if (sys_guard_hang_cnt < SYS_GUARD_HANG_MAX) {
        sys_guard_hang_cnt++;
    }

    /*
        第一级自救：不依赖主循环，直接把"要调到的占空比"设成当前上限。
        PWM 是硬件输出，定时器 2 的中断还活着，会把占空比慢慢爬到 target，
        所以即使主循环彻底卡死，灯也会亮起来（然后等看门狗复位）。
    */
    /* 无条件把目标设成旋钮上限 */
    pwm_ch0_duty_target = pwm_duty_limit_knob;
    pwm_ch1_duty_target = pwm_duty_limit_knob;
    pwm_ch0_duty_request = MAX_PWM_DUTY;
    pwm_ch1_duty_request = MAX_PWM_DUTY;

    /*
        直接把"当前占空比"也写进去：timer2 是每 2ms 才爬一格，
        2 秒的看门狗窗口里最多爬 1000 格（约 17%），指望它慢慢爬是不行的。
        这样主循环彻底卡死时灯也是立刻亮在旋钮上限。
    */
    pwm_ch0_duty_now = pwm_duty_limit_knob;
    pwm_ch1_duty_now = pwm_duty_limit_knob;
    pwm_ch0_duty_set(pwm_ch0_duty_now);
    pwm_ch1_duty_set(pwm_ch1_duty_now);

    /* 注意：不要去写 adc_state。那个状态机由 timer3 中断和 ADC 中断共同推进，
       在 timer0 中断里抢着改会和发动机的 20 连采撞车，得不偿失。 */
}

void sys_guard_self_check(void)
{
    u8 clamped = 0;

    /* 1) 关键变量范围校验：干扰把 RAM 改坏时，这些决定灯亮灭的变量会跑出合法范围 */
    if (pwm_ch0_duty_request > MAX_PWM_DUTY) {
        pwm_ch0_duty_request = MAX_PWM_DUTY;
        clamped = 1;
    }
    if (pwm_ch1_duty_request > MAX_PWM_DUTY) {
        pwm_ch1_duty_request = MAX_PWM_DUTY;
        clamped = 1;
    }
    if (pwm_ch0_duty_target > MAX_PWM_DUTY) {
        pwm_ch0_duty_target = MAX_PWM_DUTY;
        clamped = 1;
    }
    if (pwm_ch1_duty_target > MAX_PWM_DUTY) {
        pwm_ch1_duty_target = MAX_PWM_DUTY;
        clamped = 1;
    }
    if (pwm_duty_limit_knob > MAX_PWM_DUTY) {
        pwm_duty_limit_knob = MAX_PWM_DUTY;
        clamped = 1;
    }
    if (pwm_duty_limit_temp > MAX_PWM_DUTY) {
        pwm_duty_limit_temp = MAX_PWM_DUTY;
        clamped = 1;
    }
    if (pwm_duty_limit_fan > MAX_PWM_DUTY) {
        pwm_duty_limit_fan = MAX_PWM_DUTY;
        clamped = 1;
    }
    if (pwm_duty_limit_engine > MAX_PWM_DUTY) {
        pwm_duty_limit_engine = MAX_PWM_DUTY;
        clamped = 1;
    }

    /* 2) 不变量校验：主循环算出来的 target 不可能超过 limit（target = request x limit / MAX），
          超了说明变量被改坏，直接钳回去。 */
    if (0 == pwm_duty_limit_knob) {
        // 旋钮关到底：目标必须是 0（不变量 target <= limit 才成立）
        if (0 != pwm_ch0_duty_target || 0 != pwm_ch1_duty_target) {
            clamped = 1;
        }
        pwm_ch0_duty_target = 0;
        pwm_ch1_duty_target = 0;
    } else {
        if (pwm_ch0_duty_target > pwm_duty_limit_knob) {
            pwm_ch0_duty_target = pwm_duty_limit_knob;
            clamped = 1;
        }
        if (pwm_ch1_duty_target > pwm_duty_limit_knob) {
            pwm_ch1_duty_target = pwm_duty_limit_knob;
            clamped = 1;
        }
    }

    /* 3) 端口与外设寄存器自检：PWM 脚的复用功能、PWM 使能位被干扰改坏就重写 */
    if (0 != pwm_pin_state_check()) {
        if (sg_port_fix_cnt < 255) {
            sg_port_fix_cnt++;
        }
    }

#if SYS_GUARD_P02_ENABLE
    /* 4) 心跳脚 P02 的配置也一起保住 */
    if ((P0_MD0 & (0x03 << 4)) != (0x01 << 4)) {
        P0_MD0 = (P0_MD0 & ~(0x03 << 4)) | (0x01 << 4);
    }
    FOUT_S02 = GPIO_FOUT_AF_FUNC; // 只写寄存器：无条件刷新，不读回比对
#endif

    /* 5) 重写中断使能位：干扰可能把 IE 里某一位打掉，那个中断就再也不来了。
          这几句都是幂等写（写的是同一个值），重复写没有副作用。 */
    __EnableIRQ(TMR0_IRQn); // 1ms 时基（缓启动、按键扫描都靠它）
    __EnableIRQ(TMR2_IRQn); // 433 解码
    __EnableIRQ(TMR3_IRQn); // ADC 轮询
    __EnableIRQ(TMR1_IRQn); // 过热累计（5 分钟计时）
    __EnableIRQ(ADC_IRQn);  // ADC 转换完成

    if (0 == IE_EA) { // 主循环里总中断居然被关掉了：记一笔（说明有干扰/有临界区没成对）
        if (sg_ea_lost_cnt < 255) {
            sg_ea_lost_cnt++;
        }
    }
    IE_EA = 1; // 总中断

    if (clamped && sg_clamp_cnt < 255) {
        sg_clamp_cnt++;
    }
}
