#include "dbg.h"
#include "user_config.h"
#include <stdio.h>

/* 主循环圈数定义在 main.c 里（main.c 没有同名头文件），这里只给打印声明一份 */
extern volatile u16 main_loop_cnt;

#if USE_MY_DEBUG

/*
    保持区 RAM 读写自检地址：放在两个保持区槽（0x66D0 / 0x66E0，各 16 字节）
    之上的最后 16 字节，不和它们重叠。
*/
#define DBG_REPORT_PERIOD_S (2) // 周期报告的间隔，秒（打印是阻塞的，别太频繁）
#define DBG_RAM_TEST_ADDR   (0x66F0)
#define DBG_RAM_TEST_PAT_A  (0xA5)
#define DBG_RAM_TEST_PAT_B  (0x5A)

static u16 dbg_uptime_s = 0;

/* 打印一个保持区槽的原始内容（不校验，原样打出来才能看出"没保持"时的乱码长什么样） */
static void dbg_print_slot(const char *name, u8 idx)
{
    sys_retain_slot_t st;
    u8 crc_ok = 0;

    sys_retain_read_raw(idx, &st, &crc_ok);

    printf("%s: magic=%02X/%02X seq=%u d0=%u d1=%u r0=%u r1=%u lamp=%u crc=%u\n", name, (u16)st.magic,
           (u16)st.magic_inv, (u16)st.seq, (u16)st.duty0, (u16)st.duty1, (u16)st.request0, (u16)st.request1,
           (u16)st.lamp_on, (u16)crc_ok);
}

void dbg_boot_report(void)
{
    volatile u8 xdata *p;
    u8 ok = 1;

    printf("\n=== boot report ===\n");
    printf("build: bench=%u debug=%u\n", (u16)DEMO_BENCH_MODE, (u16)USE_MY_DEBUG);

    /* 1) 这次复位是什么原因 */
    printf("reset: wdt=%u (1=看门狗咬的, 0=冷上电/其它)\n", (u16)sys_guard_check_reset_cause());

    /* 2) 看门狗到底有没有真的配起来（bit4=1 且分频=0x8 才算对） */
    printf("wdt_con=0x%02X (期望 bit4=1 且低 4 位=0x8)\n", (u16)(WDT_CON & 0xFF));

    /* 3) 保持区两个槽的原始内容：和上一次上电的打印对比，就能看出跨复位到底保没保持 */
    dbg_print_slot("slotA", 0);
    dbg_print_slot("slotB", 1);
    printf("retain_valid=%u (1=这次的亮度是从上次恢复的)\n", (u16)sys_retain_is_valid());

    /* 4) 保持区地址是不是真的可读写 RAM */
    p = (volatile u8 xdata *)DBG_RAM_TEST_ADDR;
    *p = DBG_RAM_TEST_PAT_A;
    if (*p != DBG_RAM_TEST_PAT_A) {
        ok = 0;
    }
    *p = DBG_RAM_TEST_PAT_B;
    if (*p != DBG_RAM_TEST_PAT_B) {
        ok = 0;
    }
    printf("ramtest @0x%04X: %s\n", (u16)DBG_RAM_TEST_ADDR, ok ? "OK (是真 RAM)" : "NG (这块地址不可读写!)");

    printf("=== boot report end ===\n");
}

void dbg_periodic_report(void)
{
    static u16 last_t0 = 0;
    static u16 last_t2 = 0;
    static u16 last_t3 = 0;
    static u16 last_loop = 0;
    u16 d0;
    u16 d2;
    u16 d3;
    u16 dl;
    u16 now0;
    u16 now1;
    u16 req0;
    u16 req1;

    dbg_uptime_s++;
    if (0 != (dbg_uptime_s % DBG_REPORT_PERIOD_S)) {
        return; // 打印本身是阻塞的，别每秒都打，免得污染被测对象
    }

    /*
        中断/主循环增量：某个中断的使能位被干扰打掉时，它的增量会瞬间掉到 0；
        自愈把使能位重写回去之后，增量又恢复 —— 这是"抗干扰 + 自恢复"最直接的一条证据。
        正常值（每 DBG_REPORT_PERIOD_S 秒）：t0 = 1000×周期、t2 = 10000×周期、t3 ≈ 1069×周期。
    */
    SYS_ENTER_CRITICAL();
    d0 = (u16)(timer0_isr_cnt - last_t0);
    last_t0 = timer0_isr_cnt;
    d2 = (u16)(timer2_isr_cnt - last_t2);
    last_t2 = timer2_isr_cnt;
    d3 = (u16)(timer3_isr_cnt - last_t3);
    last_t3 = timer3_isr_cnt;
    dl = (u16)(main_loop_cnt - last_loop);
    last_loop = main_loop_cnt;
    now0 = pwm_ch0_duty_now;
    now1 = pwm_ch1_duty_now;
    req0 = pwm_ch0_duty_request;
    req1 = pwm_ch1_duty_request;
    SYS_EXIT_CRITICAL();

    /* 每行都控制在 40 个字符以内，免得被上位机串口工具从中间截断 */
    printf("[%us]t0=%u t2=%u t3=%u lp=%u\n", (u16)dbg_uptime_s, (u16)d0, (u16)d2, (u16)d3, (u16)dl);
    printf(" lim=%u/%u/%u/%u\n", (u16)pwm_duty_limit_knob, (u16)pwm_duty_limit_temp, (u16)pwm_duty_limit_fan,
           (u16)pwm_duty_limit_engine);
    printf(" tg=%u now=%u/%u\n", (u16)pwm_ch0_duty_target, (u16)now0, (u16)now1);
    printf(" rq=%u/%u bsy=%u\n", (u16)req0, (u16)req1, (u16)flag_power_on_busy);
    printf(" hd=%u pt=%u cl=%u ea=%u\n", (u16)sys_guard_hang_cnt, (u16)sg_port_fix_cnt, (u16)sg_clamp_cnt,
           (u16)sg_ea_lost_cnt);
    /* 自检一直在修什么？打印修复位图和被检寄存器，对照期望值就知道哪一处不一致
       期望：fx=00 md=15 f14=00 f15=09 f16=0A cn=03 pw=03 */
    printf(" fx=%02X md=%02X\n", (u16)pwm_fix_mask, (u16)(P1_MD1 & 0x3F));
    printf(" f14=%02X f15=%02X f16=%02X\n", (u16)FOUT_S14, (u16)FOUT_S15, (u16)FOUT_S16);
    printf(" cn=%02X pw=%02X\n", (u16)STMR_CNTEN, (u16)STMR_PWMEN);
    printf(" adc k=%u t=%u f=%u\n", (u16)adc_knob_raw, (u16)adc_temp_raw, (u16)adc_fan_raw);
}

void dbg_rf_report(u8 key_val, u8 key_event)
{
    printf("rf: key=%u event=%u\n", (u16)key_val, (u16)key_event);
}

#endif // USE_MY_DEBUG
