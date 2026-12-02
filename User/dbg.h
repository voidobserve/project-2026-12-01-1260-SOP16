#ifndef __APP_DBG_H__
#define __APP_DBG_H__

#include "include.h"

/*
    调试串口打印（只在 demo 板上用，量产必须把 USE_MY_DEBUG 关掉）

    为什么要有它：工程里有些东西没法靠"看代码"确认，只能上板看打印，例如
        1) 保持区那块 xdata（0x66D0/0x66E0）到底是不是真 RAM、跨复位还在不在；
        2) 看门狗到底有没有真的配起来（WDT_CON 回读）；
        3) 这次复位是冷上电、还是被看门狗咬的；
        4) 旋钮/温度/风扇/发动机的实时值。
    打印全部在主循环上下文里跑，绝不在中断里打印。
    注意：USE_MY_DEBUG=1 时串口是阻塞输出，每秒一行会把主循环拉长几毫秒，
          属于调试构建的代价，量产必须关掉。
*/

/* 上电一次：复位原因、保持区两槽的原始内容、保持区 RAM 读写自检、走的是哪条上电路径 */
void dbg_boot_report(void);

/* 每秒一次：各通道实时值 + 守护计数 */
void dbg_periodic_report(void);

/* 收到有效 433 按键事件时打印一次 */
void dbg_rf_report(u8 key_val, u8 key_event);

#endif
