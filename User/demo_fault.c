#include "demo_fault.h"
#include "user_config.h"
#include <stdio.h>

volatile u8 demo_fi_feed_enable = 1; // 1 = 正常喂狗；0 = 故意不喂（kind=3 用）

#if (DEMO_BENCH_MODE && DEMO_FAULT_INJECT)

static u16 fi_cnt = 0;
static u8 fi_kind = 0;

void demo_fault_inject(void)
{
    fi_cnt++;
    if (fi_cnt < DEMO_FAULT_PERIOD_S) {
        return;
    }
    fi_cnt = 0;

    switch (fi_kind) {
    case 0: // 写坏端口 / PWM 寄存器
        printf("FI: kind=0 port reg\n");
        P1_MD1 = 0x00;     // PWM 输出脚的模式位全清
        STMR_PWMEN = 0x00; // PWM 输出使能位清掉
        break;

    case 1: // 关掉 TMR2 / ADC / TMR1 的中断使能
        printf("FI: kind=1 irq disable\n");
        __DisableIRQ(TMR2_IRQn); // 433 采样
        __DisableIRQ(ADC_IRQn);  // ADC 转换完成
        __DisableIRQ(TMR1_IRQn); // 过热 5 分钟计时
        break;

    case 2: // 把"期望占空比"写成越界值（只有遥控器会改它，不会像 target 那样被主循环每秒重算覆盖）
        printf("FI: kind=2 variable\n");
        pwm_ch0_duty_request = 0xFFFF;
        pwm_ch1_duty_request = 0xFFFF;
        break;

    default: // 停止喂狗：先触发僵死自救，再看门狗复位
        printf("FI: kind=3 STOP FEED, wdt ~2s\n");
        demo_fi_feed_enable = 0;
        break;
    }

    fi_kind++;
    if (fi_kind > 3) {
        fi_kind = 0;
    }
}

#else

void demo_fault_inject(void)
{
}

#endif
