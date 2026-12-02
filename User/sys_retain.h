#ifndef __APP_SYS_RETAIN_H__
#define __APP_SYS_RETAIN_H__

#include "include.h"

/*
    跨复位保持区（双缓冲）

    目的：被看门狗复位、或受干扰复位之后，能立刻回到复位前的灯光状态，
          不用再走开机缓启动（那样在客户眼里就是"闪了一下/黑了很久"）。

    原理：Keil 启动代码只清链接器分配给变量的那段 xdata（现在用到 0x6373 左右），
          而链接配置声明的范围是 0x6000~0x66FF。所以 0x66D0 往后既不被使用、也不被清零。

    可靠性：存两块互为备份的快照，每次只写"序号较旧"的那一块，且 crc 最后写，
            任何时刻至少有一块是完整的 —— 除非两块同时被改坏（概率极低）。
            两块都无效就当作冷上电，退回原来的缓启动流程（失败是安全的）。

    ⚠ 维护提醒：每次构建后看一眼链接清单里的 `xdata=`，如果 xdata 用量逼近 0x66D0
      （即 > 约 1700 字节），链接器会把变量摆到保持区上，症状是"偶尔恢复出乱码"。
      真到那一步就把两个槽往上挪（比如 0x66E0 / 0x66F0）或压缩 xdata。
*/
#define SYS_RETAIN_SLOT_A_ADDR (0x66D0) // 槽 A 起始地址（xdata 绝对地址）
#define SYS_RETAIN_SLOT_B_ADDR (0x66E0) // 槽 B 起始地址（两槽相隔 16 字节，不会被写重叠）
#define SYS_RETAIN_MAGIC       (0x5B)   // 槽有效标记（改了结构就要换一个值，老数据自动作废）
#define SYS_RETAIN_MAGIC_INV   (0xA4)   // 标记反码（双保险）
#define SYS_RETAIN_VER         (2)      // 结构版本，进 magic，便于以后加字段

typedef struct
{
    u8 magic;     // SYS_RETAIN_MAGIC
    u8 magic_inv; // SYS_RETAIN_MAGIC_INV
    u16 seq;      // 序号，越大越新（写的时候 +1）
    u16 duty0;    // 复位前 pwm_ch0 的实际占空比
    u16 duty1;    // 复位前 pwm_ch1 的实际占空比
    u16 request0; // 复位前 pwm_ch0 的期望占空比（遥控器设定的档位，少了它恢复的亮度会被主循环覆盖）
    u16 request1; // 复位前 pwm_ch1 的期望占空比
    u8 lamp_on;   // 1 = 复位前是开灯状态，0 = 关灯（含旋钮关到底）
    u8 crc;       // 前面所有字节的累加和（必须放最后一个成员）
} sys_retain_slot_t;

/* 上电初始化：读两块，挑出有效且较新的那块；内部只读，不改 RAM */
void sys_retain_init(void);

/* 是否存在可用的恢复状态（1 = 有） */
u8 sys_retain_is_valid(void);

/* 取恢复数据；返回 1 表示有效 */
u8 sys_retain_get(sys_retain_slot_t *out);

/* 保存一份当前状态：内部自动写"序号较旧"的那一块，保证另一块始终完整 */
void sys_retain_save(const sys_retain_slot_t *in);

#if defined(USE_MY_DEBUG) && USE_MY_DEBUG
/* 调试用：把两个槽的原始内容读出来（不校验），给串口打印用 */
void sys_retain_read_raw(u8 slot, sys_retain_slot_t *out, u8 *crc_ok);
#endif

#endif
