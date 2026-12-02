// encoding UTF-8
/* ==========================================================================
 * 开机缓启动
 * 从上电开始把两路占空比从 0 线性抬到"旋钮允许的最大值"，避免上电瞬间灯全亮。
 * 算法：整数累加器（千分比），每 1ms 累加一次
 *     累加器 += 目标 x 1000 / 总时长；累到 1000 就把占空比 +1、余数留在累加器里
 * 好处：全程整数、没有浮点（不链接浮点库）、亮度是真正的线性上升。
 * ========================================================================== */
#include "power_on.h"
#include "user_config.h"

volatile bit flag_power_on_tick = 0; // 由 timer0 的 1 ms 中断置位
volatile bit flag_power_on_busy = 0; // 1 = 正在缓启动

static u32 power_on_acc0 = 0; // ch0 累加器（单位：千分比）
static u32 power_on_acc1 = 0; // ch1 累加器
static u16 power_on_dest = 0; // 上一拍用的目标值，目标变了要重算步长
static u32 power_on_inc = 1;  // 每 1ms 累加的步长（千分比）

/*
   走一步（每 1ms 一次）

   步长 = 目标 x 1000 / 总时长：目标 6000、总时长 8000ms 时步长 750，
   也就是每 1ms 累加 0.75，累到 1000 才让占空比 +1 —— 正好 8 秒爬满 0~100%。
   目标很小（< 8）时步长会算成 0，这里兜底成 1，否则永远爬不上去。
*/
static void power_on_step(void)
{
    u16 dest = pwm_duty_limit_knob;
    u32 inc;

    if (dest != power_on_dest) { // 旋钮在缓启动期间被拧了：按新目标重算步长
        power_on_dest = dest;

        inc = ((u32)dest * 1000) / POWER_ON_TOTAL_MS;
        if (0 == inc) {
            inc = 1;
        }

        power_on_acc0 = 0;
        power_on_acc1 = 0;
        power_on_inc = inc;
    }

    if (pwm_ch0_duty_now < dest) {
        power_on_acc0 += power_on_inc;
        if (power_on_acc0 >= 1000) {
            power_on_acc0 -= 1000;
            pwm_ch0_duty_now++;
        }
    }

    if (pwm_ch1_duty_now < dest) {
        power_on_acc1 += power_on_inc;
        if (power_on_acc1 >= 1000) {
            power_on_acc1 -= 1000;
            pwm_ch1_duty_now++;
        }
    }
}

void power_on_handle(void)
{
    u8 i;

    /*
        先等旋钮通道出第一轮有效值再进循环。
        刚上电时 adc_knob_raw 还是 0，而循环体第一句就是 knob_limit_update()，
        会被判成"旋钮关到底" -> pwm_duty_limit_knob = 0 -> 退出条件 now<limit 立刻为假，
        这个函数据此就白跑了（以前实际渐亮是 timer2 每 2ms 爬一格，不是这里的曲线）。
        ADC 通道轮询一轮约 9.35ms，这里等 30ms 留足余量，期间照常喂狗。
    */
    for (i = 0; i < POWER_ON_RESTORE_WAIT_MS; i++) {
        sys_guard_feed();
        delay_ms(1);
    }

    pwm_ch0_duty_now = 0;
    pwm_ch1_duty_now = 0;
    flag_power_on_busy = 1; // 告诉 timer2 中断：现在别自己调占空比

    /* 等到两路都到当前上限才退出。上限会随旋钮变化，所以每轮都刷新一次。 */
    while (pwm_ch0_duty_now < pwm_duty_limit_knob || pwm_ch1_duty_now < pwm_duty_limit_knob) {
        sys_guard_feed();    // 缓启动最多阻塞 8s，这里必须喂狗，否则会被看门狗咬
        knob_limit_update(); // 重新读旋钮，更新 pwm_duty_limit_knob

        if (flag_pwm_duty_sub) { // 缓启动期间把这个节拍丢掉，别让它攒到缓启动之后
            flag_pwm_duty_sub = 0;
        }

        if (flag_power_on_tick) { // 1 ms 到点
            flag_power_on_tick = 0;
            power_on_step();
        }

        pwm_ch0_duty_set(pwm_ch0_duty_now);
        pwm_ch1_duty_set(pwm_ch1_duty_now);
    }

    /* 缓启动结束，立刻把"当前值"同步给目标值，后面主循环从这里接着调。
       注意：不要同步 expect_*。它还要再乘一次旋钮系数，赋成当前值会让灯变暗。 */
    {
        u16 cur_ch0, cur_ch1;

        SYS_ENTER_CRITICAL();
        cur_ch0 = pwm_ch0_duty_now;
        cur_ch1 = pwm_ch1_duty_now;
        SYS_EXIT_CRITICAL();

        SYS_ENTER_CRITICAL();
        pwm_ch0_duty_target = cur_ch0;
        pwm_ch1_duty_target = cur_ch1;
        SYS_EXIT_CRITICAL();
    }

    flag_power_on_busy = 0; // 退出缓启动
}

/*
    复位后直接到位（跳过缓启动）

    被看门狗咬过、或被干扰复位之后，灯本来还亮着，如果再走 6.6s 缓启动，
    客户看到的就是"闪了一下/黑了很久"。这里直接用保持区里的状态恢复。

    顺序：先等一轮 ADC（旋钮通道约 9.35ms 一轮，留 30ms 余量，期间照常喂狗），
    拿到当前旋钮上限，再把占空比直接写进 PWM 比较寄存器。
*/
void power_on_restore(u8 lamp_on_if_unknown)
{
    sys_retain_slot_t st;
    u8 i;

    for (i = 0; i < POWER_ON_RESTORE_WAIT_MS; i++) {
        sys_guard_feed(); // 这里也是阻塞，必须喂狗
        delay_ms(1);
    }

    knob_limit_update(); // 拿到当前旋钮给出的上限

    if (0 == sys_retain_get(&st)) {
        // 没记住状态：按调用方给的默认值（看门狗复位时默认按当前旋钮上限点亮）
        st.lamp_on = lamp_on_if_unknown;
        st.duty0 = (lamp_on_if_unknown) ? pwm_duty_limit_knob : 0;
        st.duty1 = st.duty0;
        st.request0 = (lamp_on_if_unknown) ? MAX_PWM_DUTY : 0;
        st.request1 = st.request0;
    } else if (st.lamp_on) {
        // 复位前是开灯的：按当时的亮度恢复，但要受当前旋钮上限约束
        if (st.duty0 > pwm_duty_limit_knob) {
            st.duty0 = pwm_duty_limit_knob;
        }
        if (st.duty1 > pwm_duty_limit_knob) {
            st.duty1 = pwm_duty_limit_knob;
        }
    } else {
        // 复位前是关灯状态：保持关灯
        st.duty0 = 0;
        st.duty1 = 0;
        st.request0 = 0;
        st.request1 = 0;
    }

    /*
        注意：request 一定要恢复，否则主循环下一轮会用
        target = request x limit / MAX 把刚写回去的亮度覆盖成"旋钮上限"。
    */
    pwm_ch0_duty_now = st.duty0;
    pwm_ch1_duty_now = st.duty1;
    pwm_ch0_duty_target = st.duty0;
    pwm_ch1_duty_target = st.duty1;
    pwm_ch0_duty_request = st.request0;
    pwm_ch1_duty_request = st.request1;

    pwm_ch0_duty_set(st.duty0);
    pwm_ch1_duty_set(st.duty1);

    if (0 == st.duty0) {
        pwm_ch0_disable();
    } else {
        pwm_ch0_enable();
    }
    if (0 == st.duty1) {
        pwm_ch1_disable();
    } else {
        pwm_ch1_enable();
    }

    flag_power_on_busy = 0; // 不在缓启动状态，允许 timer2 继续调节
}
