#include "rf.h"

// 标志位，是否处于rf对码模式
// 0--未处于
// 1--正在对码，等待按键长按
// 2--已经对完码，等待按键松手
volatile u8 rf_learn_step = 0;

// rf对码期间，用于临时存放遥控器地址的变量
// 在 rf_key_id_get() 函数中取得，如果对码成功，则直接应用该地址，写入flash
volatile u32 rf_addr_tmp = 0xFFFFFFFF;
volatile rf_remote_t rf_remote = {0};

volatile bit flag_rf_enable = 0;     // 标志位，是否使能rf遥控器的功能
volatile bit flag_rf_data_ready = 0; // 是否接收到了rf信号
volatile u32 rf_raw = 0;             // 存放接收到的rf数据

// 定义遥控器按键的事件（每个按键：按下/长按/持续/松手）
enum RF_KEY_EVENT
{
    RF_KEY_EVENT_NONE = 0,
    RF_KEY_EVENT_ID_1_PRESS,
    RF_KEY_EVENT_ID_1_LONG,
    RF_KEY_EVENT_ID_1_HOLD,
    RF_KEY_EVENT_ID_1_LOOSE,

    RF_KEY_EVENT_ID_2_PRESS,
    RF_KEY_EVENT_ID_2_LONG,
    RF_KEY_EVENT_ID_2_HOLD,
    RF_KEY_EVENT_ID_2_LOOSE,

    RF_KEY_EVENT_ID_3_PRESS,
    RF_KEY_EVENT_ID_3_LONG,
    RF_KEY_EVENT_ID_3_HOLD,
    RF_KEY_EVENT_ID_3_LOOSE,

    RF_KEY_EVENT_ID_4_PRESS,
    RF_KEY_EVENT_ID_4_LONG,
    RF_KEY_EVENT_ID_4_HOLD,
    RF_KEY_EVENT_ID_4_LOOSE,

    RF_KEY_EVENT_ID_5_PRESS,
    RF_KEY_EVENT_ID_5_LONG,
    RF_KEY_EVENT_ID_5_HOLD,
    RF_KEY_EVENT_ID_5_LOOSE,

    RF_KEY_EVENT_ID_6_PRESS,
    RF_KEY_EVENT_ID_6_LONG,
    RF_KEY_EVENT_ID_6_HOLD,
    RF_KEY_EVENT_ID_6_LOOSE,

    RF_KEY_EVENT_ID_7_PRESS,
    RF_KEY_EVENT_ID_7_LONG,
    RF_KEY_EVENT_ID_7_HOLD,
    RF_KEY_EVENT_ID_7_LOOSE,

    RF_KEY_EVENT_ID_8_PRESS,
    RF_KEY_EVENT_ID_8_LONG,
    RF_KEY_EVENT_ID_8_HOLD,
    RF_KEY_EVENT_ID_8_LOOSE,

    RF_KEY_EVENT_ID_9_PRESS,
    RF_KEY_EVENT_ID_9_LONG,
    RF_KEY_EVENT_ID_9_HOLD,
    RF_KEY_EVENT_ID_9_LOOSE,

    RF_KEY_EVENT_ID_10_PRESS,
    RF_KEY_EVENT_ID_10_LONG,
    RF_KEY_EVENT_ID_10_HOLD,
    RF_KEY_EVENT_ID_10_LOOSE,

    RF_KEY_EVENT_ID_11_PRESS,
    RF_KEY_EVENT_ID_11_LONG,
    RF_KEY_EVENT_ID_11_HOLD,
    RF_KEY_EVENT_ID_11_LOOSE,

    RF_KEY_EVENT_ID_12_PRESS,
    RF_KEY_EVENT_ID_12_LONG,
    RF_KEY_EVENT_ID_12_HOLD,
    RF_KEY_EVENT_ID_12_LOOSE,

#if USE_MY_TEST_433_REMOTE

    // 测试时使用到的按键事件，实际不使用
    RF_KEY_EVENT_ID_TEST_1_PRESS,
    RF_KEY_EVENT_ID_TEST_1_LONG,
    RF_KEY_EVENT_ID_TEST_1_HOLD,
    RF_KEY_EVENT_ID_TEST_1_LOOSE,

    RF_KEY_EVENT_ID_TEST_2_PRESS,
    RF_KEY_EVENT_ID_TEST_2_LONG,
    RF_KEY_EVENT_ID_TEST_2_HOLD,
    RF_KEY_EVENT_ID_TEST_2_LOOSE,

    RF_KEY_EVENT_ID_TEST_3_PRESS,
    RF_KEY_EVENT_ID_TEST_3_LONG,
    RF_KEY_EVENT_ID_TEST_3_HOLD,
    RF_KEY_EVENT_ID_TEST_3_LOOSE,

    RF_KEY_EVENT_ID_TEST_4_PRESS,
    RF_KEY_EVENT_ID_TEST_4_LONG,
    RF_KEY_EVENT_ID_TEST_4_HOLD,
    RF_KEY_EVENT_ID_TEST_4_LOOSE,

#endif // #if USE_MY_TEST_433_REMOTE
};

#define RF_KEY_EFFECT_EVENT_NUMS (5) // 单个按键的有效事件个数 (按下、单击、长按、持续、松开)
/* 编译期自检：表的列数必须正好等于 KEY_EVENT 的枚举个数（UP 是最后一个）。
   以后谁往 KEY_EVENT 里加事件而忘了加表列，这里会直接编译报错，而不是静默错位。 */
typedef char rf_table_width_check[(RF_KEY_EFFECT_EVENT_NUMS == KEY_EVENT_UP) ? 1 : -1];
// 控制一路PWM遥控器对应的表格
static const u8 rf_key_1_event_table[][RF_KEY_EFFECT_EVENT_NUMS + 1] = {
    {RF_KEY_ID_9, RF_KEY_EVENT_ID_9_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_9_LONG, RF_KEY_EVENT_ID_9_HOLD,
     RF_KEY_EVENT_ID_9_LOOSE}, //
    {RF_KEY_ID_10, RF_KEY_EVENT_ID_10_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_10_LONG, RF_KEY_EVENT_ID_10_HOLD,
     RF_KEY_EVENT_ID_10_LOOSE}, //
    {RF_KEY_ID_11, RF_KEY_EVENT_ID_11_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_11_LONG, RF_KEY_EVENT_ID_11_HOLD,
     RF_KEY_EVENT_ID_11_LOOSE}, //
    {RF_KEY_ID_12, RF_KEY_EVENT_ID_12_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_12_LONG, RF_KEY_EVENT_ID_12_HOLD,
     RF_KEY_EVENT_ID_12_LOOSE}, //
};

// 控制两路PWM遥控器对应的表格
static const u8 rf_key_1_2_event_table[][RF_KEY_EFFECT_EVENT_NUMS + 1] = {
    {RF_KEY_ID_1, RF_KEY_EVENT_ID_1_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_1_LONG, RF_KEY_EVENT_ID_1_HOLD,
     RF_KEY_EVENT_ID_1_LOOSE}, //
    {RF_KEY_ID_2, RF_KEY_EVENT_ID_2_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_2_LONG, RF_KEY_EVENT_ID_2_HOLD,
     RF_KEY_EVENT_ID_2_LOOSE}, //
    {RF_KEY_ID_3, RF_KEY_EVENT_ID_3_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_3_LONG, RF_KEY_EVENT_ID_3_HOLD,
     RF_KEY_EVENT_ID_3_LOOSE}, //
    {RF_KEY_ID_4, RF_KEY_EVENT_ID_4_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_4_LONG, RF_KEY_EVENT_ID_4_HOLD,
     RF_KEY_EVENT_ID_4_LOOSE}, //
    {RF_KEY_ID_5, RF_KEY_EVENT_ID_5_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_5_LONG, RF_KEY_EVENT_ID_5_HOLD,
     RF_KEY_EVENT_ID_5_LOOSE}, //
    {RF_KEY_ID_6, RF_KEY_EVENT_ID_6_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_6_LONG, RF_KEY_EVENT_ID_6_HOLD,
     RF_KEY_EVENT_ID_6_LOOSE}, //
    {RF_KEY_ID_7, RF_KEY_EVENT_ID_7_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_7_LONG, RF_KEY_EVENT_ID_7_HOLD,
     RF_KEY_EVENT_ID_7_LOOSE}, //
    {RF_KEY_ID_8, RF_KEY_EVENT_ID_8_PRESS, RF_KEY_EVENT_NONE, RF_KEY_EVENT_ID_8_LONG, RF_KEY_EVENT_ID_8_HOLD,
     RF_KEY_EVENT_ID_8_LOOSE}, //
};

static u8 rf_key_id_get(void); // 前向声明（定义在下面，必须是 static，否则与定义冲突）
volatile struct key_driver_param rf_key_param = {
    // 编译器不支持指定成员赋值的写法，会报错：
    RF_KEY_SCAN_CIRCLE_TIMES, // .scan_times 扫描频率，单位：ms
    0,                        // .cur_scan_times 按键扫描频率, 单位ms，由1ms的定时器中断内累加，在key_scan()中清零
    0,                        // .last_key

    0,                   // .filter_value
    0,                   // .filter_cnt
    RF_KEY_FILTER_TIMES, // .filter_time 按键消抖次数，与扫描频率有关（rf按键不消抖）

    RF_LONG_PRESS_TIME_THRESHOLD_MS / RF_KEY_SCAN_CIRCLE_TIMES,                                     // .long_time
    (RF_LONG_PRESS_TIME_THRESHOLD_MS + RF_HOLD_PRESS_TIME_THRESHOLD_MS) / RF_KEY_SCAN_CIRCLE_TIMES, // .hold_time
    0,                                                                                              // .press_cnt

    0,                                                // .click_cnt
    0,                                                // .click_delay_cnt
    RF_KEY_CLICK_DELAY_MS / RF_KEY_SCAN_CIRCLE_TIMES, // .click_delay_time
    0,                                                // .notify_value
    KEY_TYPE_RF,                                      // .key_type
    rf_key_id_get,                                    // .get_value

    NO_KEY,         // .latest_key_val
    KEY_EVENT_NONE, // .latest_key_event
}; // volatile struct key_driver_param rf_key_param

/**
 * @brief 获取 rf 遥控器按键键值，供 key_driver 调用
 *          这里不能区分遥控器类型，只能获取遥控器按键
 *
 * @return u8
 */
static u8 rf_key_id_get(void)
{
    u32 rf_frame = 0; // 一帧原始数据（24 位有效），TMR2 中断会整帧改写
    u8 ret = NO_KEY;  // 本轮解出来的键值
    /* 超时保持用的两个量（只在主循环里访问，不需要 volatile） */
    static u16 rf_key_hold_cnt = 0;     // 还能保持多少次扫描
    static u8 rf_key_last_val = NO_KEY; // 上一次解出来的有效键值

    if (flag_rf_data_ready) {
        SYS_ENTER_CRITICAL(); // 取帧和清标志一起做，免得把刚收到的新帧清掉
        rf_frame = rf_raw;
        rf_raw = 0;
        flag_rf_data_ready = 0;
        SYS_EXIT_CRITICAL();
    }

    if (rf_frame) {
        ret = ((u8)rf_frame) & 0xFF; // 获取低8位作为键值

        if (rf_learn_step) {
            // 如果在rf对码期间，直接获取地址

            if (RF_KEY_ID_12 == (ret & 0x0F)) {
                rf_addr_tmp = ((u32)rf_frame) >> 4; // 数据高20位是地址，低4位是键值
                ret &= 0x0F;
            } else if (RF_KEY_ID_1 == ret) {
                // 如果是控制两路PWM的遥控器在对码
                rf_addr_tmp = ((u32)rf_frame) >> 8; // 数据高16位是地址，低8位是键值
            }

        } else {
            // 如果不在rf对码期间，并且遥控器的地址不一致

            if (rf_remote.is_addr_valid == RF_ADDR_VALID_FLAG) {
                // 如果之前存放了有效的遥控器的地址
                // 判断遥控器类型：
                if (1 == rf_remote.rf_remote_type && (rf_frame >> 4) == rf_remote.rf_addr) {
                    // 如果是控制一路PWM的遥控器，接收到的数据低4位是键值
                    ret &= 0x0F;
                } else if (2 == rf_remote.rf_remote_type && (rf_frame >> 8) == rf_remote.rf_addr) {
                    // 如果是控制两路PWM的遥控器，接收到的数据低8位是键值
                } else {
                    // 如果遥控器的地址不一样
                    ret = NO_KEY;
                }
            } else {
                // 如果之前没有存放有效的遥控器的地址
                ret = NO_KEY;
            }
        }
    }

    if (ret != NO_KEY) {
        // 这一轮拿到了有效键值：重新开始保持计时，并记住是哪个键
        rf_key_hold_cnt = RF_KEY_HOLD_TIMES;
        rf_key_last_val = ret;
        return (u8)ret;
    }

    /* 这一轮没拿到有效键值（没有新帧，或地址不匹配）：
       窗口内仍然认为上一次的键还按着，避免遥控器帧与帧之间的空隙把按键闪断。 */
    if (rf_key_hold_cnt) {
        rf_key_hold_cnt--;
        return (u8)rf_key_last_val;
    }

    return NO_KEY;
}

/**
 * @brief rf_key_event_map 的子函数：把键值和 key_scan() 得到的事件，查表换成遥控器按键的事件
 *
 * @param key_val 遥控器按键键值
 * @param key_event key_scan() 得到的按键事件 KEY_EVENT
 * @param table_index 在哪个表格中进行查表，
 *                      1--在控制一路PWM遥控器对应的表格
 *                      2--控制两路PWM遥控器对应的表格
 * @return u8
 */
static u8 rf_key_event_map(const u8 key_val, const u8 key_event, const u8 table_index)
{
    u8 ret_key_event = RF_KEY_EVENT_NONE;
    u8 i = 0;
    if (1 == table_index) {
        for (i = 0; i < ARRAY_SIZE(rf_key_1_event_table); i++) {
            // 如果往 KEY_EVENT 枚举中添加了新的按键事件，这里查表的方法就会失效，需要手动修改
            if (key_val == rf_key_1_event_table[i][0]) {
                ret_key_event = rf_key_1_event_table[i][key_event];
                break;
            }
        }
    } else if (2 == table_index) {
        for (i = 0; i < ARRAY_SIZE(rf_key_1_2_event_table); i++) {
            // 如果往 KEY_EVENT 枚举中添加了新的按键事件，这里查表的方法就会失效，需要手动修改
            if (key_val == rf_key_1_2_event_table[i][0]) {
                ret_key_event = rf_key_1_2_event_table[i][key_event];
                break;
            }
        }
    } else {
        // 传参有误
    }

    return ret_key_event;
}

/**
 * @brief 把键值和 key_scan() 得到的事件，换成遥控器按键的事件（内部区分遥控器类型）
 *          函数内部会做遥控器类型区分
 *
 * @param key_val 遥控器按键键值
 * @param key_event key_scan() 得到的按键事件 KEY_EVENT
 * @return u8 查到的事件，查不到返回 RF_KEY_EVENT_NONE
 */
static u8 rf_key_event_get(const u8 key_val, const u8 key_event)
{
    volatile u8 ret_key_event = RF_KEY_EVENT_NONE;
    u8 i = 0;

    if (rf_learn_step) {
        // 如果在对码阶段
        /*
            先判断之前是否存放了有效的遥控器
                如果有，判断现在读到的遥控器按键是否与存放的遥控器信息一致
                    如果一致，进行查表
                    如果不一致，判断键值是不是对码按键
                        如果是1+2双路PWM遥控器的对码按键
                        如果是单路PWM遥控器的对码按键
                如果没有，判断键值是不是对码按键
                    如果是1+2双路PWM遥控器的对码按键
                    如果是单路PWM遥控器的对码按键
        */
        if (rf_addr_tmp == rf_remote.rf_addr && rf_remote.is_addr_valid == RF_ADDR_VALID_FLAG) {
            // 之前存放了有效的遥控器，并且现在读到的遥控器的地址一样
            if (1 == rf_remote.rf_remote_type) {
                // 单路PWM遥控器
                ret_key_event = rf_key_event_map(key_val, key_event, 1);
            } else if (2 == rf_remote.rf_remote_type) {
                // 1+2两路PWM遥控器
                ret_key_event = rf_key_event_map(key_val, key_event, 2);
            }
        } else {
            // 现在读到的遥控器按键是否与存放的遥控器信息不一致，或者之前没有存放有效的遥控器
            // 开始判断是不是对码按键
            if (RF_KEY_ID_1 == key_val) {
                // 如果是1+2双路PWM遥控器的对码按键
                ret_key_event = rf_key_event_map(key_val, key_event, 2);

            } else if (RF_KEY_ID_12 == key_val) {
                // 如果是单路PWM遥控器的对码按键
                ret_key_event = rf_key_event_map(key_val, key_event, 1);
            } else {
            }
        }
    } // if (rf_learn_step) // 如果在对码阶段
    else {
        // 如果不在对码阶段
        if (rf_addr_tmp == rf_remote.rf_addr && rf_remote.is_addr_valid == RF_ADDR_VALID_FLAG) {
            // 之前存放了有效的遥控器，并且现在读到的遥控器的地址一样
            if (1 == rf_remote.rf_remote_type) {
                // 单路PWM遥控器
                ret_key_event = rf_key_event_map(key_val, key_event, 1);
            } else if (2 == rf_remote.rf_remote_type) {
                // 1+2两路PWM遥控器
                ret_key_event = rf_key_event_map(key_val, key_event, 2);
            }
        } else {
        }
    }

    return ret_key_event;
}

//  函数内部会做遥控器类型区分
void rf_key_handle(void)
{
    u8 rf_key_event = RF_KEY_EVENT_NONE;

    // 如果是无效的按键信息，函数直接返回
    if (rf_key_param.latest_key_val == NO_KEY) {
        return;
    }

    rf_key_event = rf_key_event_get(rf_key_param.latest_key_val, rf_key_param.latest_key_event);

#if USE_MY_DEBUG
    dbg_rf_report(rf_key_param.latest_key_val, rf_key_param.latest_key_event); // 打印收到的键值和事件
#endif
    rf_key_param.latest_key_val = NO_KEY;
    rf_key_param.latest_key_event = KEY_EVENT_NONE;

    { // 用于进行对码的代码块
        static u8 last_key_event = KEY_EVENT_NONE;

        if (1 == rf_learn_step) // 处于rf对码期间，才进入
        {
            // 如果上一次检测到的按键【键值和事件】 与最新检测到的【键值和事件】相等，说明是同一个按键长按
            if (last_key_event == rf_key_event) {
                // 只有按下 开机/关机 按键，才进行对码
                if (RF_KEY_EVENT_ID_1_HOLD == rf_key_event || RF_KEY_EVENT_ID_12_HOLD == rf_key_event) {
                    // 如果一定要长按一段时间在对码，可以加上下面的语句：
                    {
                        // 存放对码的地址
                        rf_remote.is_addr_valid = RF_ADDR_VALID_FLAG; // 表示记录了一个有效的按键地址
                        rf_remote.rf_addr = rf_addr_tmp;
                        // 记录遥控器的类型：
                        if (RF_KEY_EVENT_ID_1_HOLD == rf_key_event) {
                            // 2--1+2两路PWM遥控器
                            rf_remote.rf_remote_type = 2;
                        } else // RF_KEY_EVENT_ID_12_HOLD == rf_key_event
                        {
                            // 1--单路PWM遥控器
                            rf_remote.rf_remote_type = 1;
                        }

                        sys_guard_feed(); // flash 擦写是忙等，前后各喂一次，别让看门狗/僵死检测误判
                        flash_sector_erase(FLASH_START_ADDR);
                        flash_program(FLASH_START_ADDR, (u8 *)&rf_remote, sizeof(rf_remote));
                        sys_guard_feed(); // 写完了再喂一次

#if USE_MY_DEBUG
#endif
                        rf_learn_step = 2; // 对码完成后，等待按键松手
                    }
                }
            } else {
                last_key_event = rf_key_event;
            }
        } else if (2 == rf_learn_step) // 等待对码按键松手
        {
            if (RF_KEY_EVENT_ID_1_LOOSE == rf_key_event || /* 如果检测到控制两路PWM的遥控器的开关按键松手 */
                RF_KEY_EVENT_ID_12_LOOSE == rf_key_event)  /* 如果检测到控制一路PWM的遥控器的开关按键松手 */
            {
                rf_learn_step = 0; // 退出对码/学习
                return;
            }
        }

    } // 用于进行对码的代码块

    // 如果按键地址无效，未进行对码，函数直接返回，不进行键值处理
    // 正在进行对码，不进行键值处理
    if (RF_ADDR_VALID_FLAG != rf_remote.is_addr_valid) /* 如果之前未进行对码，不进行键值处理 */
    {
        return;
    }

    // 正在学习，但是接收到的按键地址与记录的地址一样:
    if (rf_learn_step && rf_remote.rf_addr == rf_addr_tmp) {
        // 如果还在对码/学习过程中，退出对码/学习
        rf_learn_step = 0;
    }

    switch (rf_key_event) {
    case RF_KEY_EVENT_ID_1_PRESS: // ON/OFF

        // 只要有一路开启，便认为灯光已经打开：
        if (pwm_ch0_status_get() || pwm_ch1_status_get()) {
            pwm_ch0_duty_request = 0;
            pwm_ch1_duty_request = 0;
        } else {
            pwm_ch0_duty_request = MAX_PWM_DUTY;
            pwm_ch1_duty_request = MAX_PWM_DUTY;
        }

        break;

    case RF_KEY_EVENT_ID_2_PRESS: // 1+2按键，亮度设置为100%

        pwm_ch0_duty_request = MAX_PWM_DUTY;
        pwm_ch1_duty_request = MAX_PWM_DUTY;

        break;

    case RF_KEY_EVENT_ID_3_PRESS: // 增加 pwm_channel_0 duty

        pwm_ch0_duty_request += RF_KEY_DUTY_STEP; // 每次调节5%
        if (pwm_ch0_duty_request > PWM_DUTY_100_PERCENT) {
            // 防止溢出
            pwm_ch0_duty_request = PWM_DUTY_100_PERCENT;
        }

        // 主函数会频繁调用该语句，可以优化掉：

        break;

    case RF_KEY_EVENT_ID_3_HOLD: // 增加 pwm_channel_0 duty

        pwm_ch0_duty_request +=
            PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS);
        if (pwm_ch0_duty_request > PWM_DUTY_100_PERCENT) {
            // 防止溢出
            pwm_ch0_duty_request = PWM_DUTY_100_PERCENT;
        }

        break;

    case RF_KEY_EVENT_ID_4_PRESS: // 增加 pwm_channel_1 duty

        pwm_ch1_duty_request += RF_KEY_DUTY_STEP; // 每次调节5%
        if (pwm_ch1_duty_request > PWM_DUTY_100_PERCENT) {
            // 防止溢出
            pwm_ch1_duty_request = PWM_DUTY_100_PERCENT;
        }

        // 主函数会频繁调用该语句，可以优化掉：

        break;

    case RF_KEY_EVENT_ID_4_HOLD: // 增加 pwm_channel_1 duty

        pwm_ch1_duty_request +=
            PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS);
        if (pwm_ch1_duty_request > PWM_DUTY_100_PERCENT) {
            // 防止溢出
            pwm_ch1_duty_request = PWM_DUTY_100_PERCENT;
        }

        break;

    case RF_KEY_EVENT_ID_5_PRESS: // set pwm_channel_0 50%

        pwm_ch0_duty_request = PWM_DUTY_50_PERCENT;

        break;

    case RF_KEY_EVENT_ID_6_PRESS: // set pwm_channel_1 50%

        pwm_ch1_duty_request = PWM_DUTY_50_PERCENT;

        break;

    case RF_KEY_EVENT_ID_7_PRESS: // 减小 pwm_channel_0 duty

        if (pwm_ch0_duty_request >= RF_KEY_DUTY_STEP) // 如果当前pwm占空比大于最大占空比的5%
        {
            // pwm_ch0_duty_request -= (pwm_duty_limit_knob * 5 / 100); // 每次调节5%（以旋钮限制的占空比为100%）
            pwm_ch0_duty_request -= RF_KEY_DUTY_STEP; // 每次调节5%
            if (pwm_ch0_duty_request < RF_KEY_DUTY_STEP) {
                pwm_ch0_duty_request = 0;
            }
        } else {
            // 如果  pwm_ch0_duty_request 已经小于 最大占空比的5% RF_KEY_DUTY_STEP
            pwm_ch0_duty_request = 0;
        }

        // 主函数会频繁调用该语句，可以优化掉：

        break;

    case RF_KEY_EVENT_ID_7_HOLD: // 减小 pwm_channel_0 duty

        if (pwm_ch0_duty_request >=
            (PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS))) {
            pwm_ch0_duty_request -=
                PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS);

            if (pwm_ch0_duty_request <
                (PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS))) {
                pwm_ch0_duty_request = 0;
            }
        } else {
            pwm_ch0_duty_request = 0;
        }

        break;

    case RF_KEY_EVENT_ID_8_PRESS: // 减小 pwm_channel_1 duty

        if (pwm_ch1_duty_request >= RF_KEY_DUTY_STEP) // 如果当前pwm占空比大于最大占空比的5%
        {
            pwm_ch1_duty_request -= RF_KEY_DUTY_STEP; // 每次调节5%
            if (pwm_ch1_duty_request < RF_KEY_DUTY_STEP) {
                pwm_ch1_duty_request = 0;
            }
        } else {
            // 如果  pwm_ch1_duty_request 已经小于 最大占空比的5% RF_KEY_DUTY_STEP
            pwm_ch1_duty_request = 0;
        }

        // 主函数会频繁调用该语句，可以优化掉：

        break;

    case RF_KEY_EVENT_ID_8_HOLD: // 减小 pwm_channel_1 duty

        if (pwm_ch1_duty_request >=
            (PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS))) {
            pwm_ch1_duty_request -=
                PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS);

            if (pwm_ch1_duty_request <
                (PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS))) {
                pwm_ch1_duty_request = 0;
            }
        } else {
            pwm_ch1_duty_request = 0;
        }

        break;

    // ===========================================================================
    // 只控制一路PWM的遥控器，在软件上是两路一起控制
    case RF_KEY_EVENT_ID_9_PRESS: // 加大 pwm_channel_0 占空比； 加大 pwm_channel_1 占空比

        pwm_ch0_duty_request += RF_KEY_DUTY_STEP; // 每次调节5%
        if (pwm_ch0_duty_request > PWM_DUTY_100_PERCENT) {
            // 防止溢出
            pwm_ch0_duty_request = PWM_DUTY_100_PERCENT;
        }

        pwm_ch1_duty_request += RF_KEY_DUTY_STEP; // 每次调节5%
        if (pwm_ch1_duty_request > PWM_DUTY_100_PERCENT) {
            // 防止溢出
            pwm_ch1_duty_request = PWM_DUTY_100_PERCENT;
        }

        // 主函数会频繁调用该语句，可以优化掉：

        break;

    case RF_KEY_EVENT_ID_9_HOLD: // 加大 pwm_channel_0 占空比； 加大 pwm_channel_1 占空比

        /*
            长按无极调节：
                相邻两次 HOLD 的间隔 = RF_HOLD_PRESS_TIME_THRESHOLD_MS（150ms）
                走完 0~100% 的总时间 = RF_ADJUST_TOTAL_TIMES_FOR_HOLD（6000ms）
                所以每次步长 = PWM_DUTY_100_PERCENT / (6000/150) = 6000/40 = 150（约 2.5%）
            下面直接用宏算，改上面两个宏就会自动跟着变，不用再改这里。
        */

        pwm_ch0_duty_request +=
            PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS);
        if (pwm_ch0_duty_request > PWM_DUTY_100_PERCENT) {
            // 防止溢出
            pwm_ch0_duty_request = PWM_DUTY_100_PERCENT;
        }

        pwm_ch1_duty_request +=
            PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS);
        if (pwm_ch1_duty_request > PWM_DUTY_100_PERCENT) {
            // 防止溢出
            pwm_ch1_duty_request = PWM_DUTY_100_PERCENT;
        }

        break;

    case RF_KEY_EVENT_ID_10_PRESS: // 设置 pwm_channel_0 占空比为50%； 设置 pwm_channel_1 占空比为50%

        pwm_ch0_duty_request = PWM_DUTY_50_PERCENT;
        pwm_ch1_duty_request = PWM_DUTY_50_PERCENT;

        break;

    case RF_KEY_EVENT_ID_11_PRESS: // 减小 pwm_channel_0 占空比；减小 pwm_channel_1 占空比

        if (pwm_ch0_duty_request >= RF_KEY_DUTY_STEP) // 如果当前pwm占空比大于最大占空比的5%
        {
            // pwm_ch0_duty_request -= (pwm_duty_limit_knob * 5 / 100); // 每次调节5%（以旋钮限制的占空比为100%）
            pwm_ch0_duty_request -= RF_KEY_DUTY_STEP; // 每次调节5%
            if (pwm_ch0_duty_request < RF_KEY_DUTY_STEP) {
                pwm_ch0_duty_request = 0;
            }
        } else {
            // 如果  pwm_ch0_duty_request 已经小于 最大占空比的5% RF_KEY_DUTY_STEP
            pwm_ch0_duty_request = 0;
        }

        if (pwm_ch1_duty_request >= RF_KEY_DUTY_STEP) // 如果当前pwm占空比大于最大占空比的5%
        {
            // pwm_ch1_duty_request -= (pwm_duty_limit_knob * 5 / 100); // 每次调节5%（以旋钮限制的占空比为100%）
            pwm_ch1_duty_request -= RF_KEY_DUTY_STEP; // 每次调节5%
            if (pwm_ch1_duty_request < RF_KEY_DUTY_STEP) {
                pwm_ch1_duty_request = 0;
            }
        } else {
            // 如果  pwm_ch1_duty_request 已经小于 最大占空比的5% RF_KEY_DUTY_STEP
            pwm_ch1_duty_request = 0;
        }

        // 主函数会频繁调用该语句，可以优化掉：

        break;

    case RF_KEY_EVENT_ID_11_HOLD: // 减小 pwm_channel_0 占空比；减小 pwm_channel_0 占空比

        if (pwm_ch0_duty_request >=
            (PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS))) {
            pwm_ch0_duty_request -=
                PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS);

            if (pwm_ch0_duty_request <
                (PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS))) {
                pwm_ch0_duty_request = 0;
            }
        } else {
            pwm_ch0_duty_request = 0;
        }

        if (pwm_ch1_duty_request >=
            (PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS))) {
            pwm_ch1_duty_request -=
                PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS);

            if (pwm_ch1_duty_request <
                (PWM_DUTY_100_PERCENT / (RF_ADJUST_TOTAL_TIMES_FOR_HOLD / RF_HOLD_PRESS_TIME_THRESHOLD_MS))) {
                pwm_ch1_duty_request = 0;
            }
        } else {
            pwm_ch1_duty_request = 0;
        }

        break;

    case RF_KEY_EVENT_ID_12_PRESS: // 控制 pwm_channel_0 开关的按键

        if (pwm_ch0_status_get() || pwm_ch1_status_get()) // 如果PWM已经使能
        {
            pwm_ch0_duty_request = 0;
            pwm_ch1_duty_request = 0;
        } else // 如果PWM未使能
        {
            pwm_ch0_duty_request = MAX_PWM_DUTY;
            pwm_ch1_duty_request = MAX_PWM_DUTY;
        }

        break;

#if USE_MY_TEST_433_REMOTE // 测试时使用的遥控器按键和功能，实际不使用

    case RF_KEY_EVENT_ID_TEST_1_PRESS:

        if (pwm_duty_limit_knob <= (MAX_PWM_DUTY - RF_KEY_TEST_DUTY_STEP)) {
            pwm_duty_limit_knob += RF_KEY_TEST_DUTY_STEP;
        }

        break;

    case RF_KEY_EVENT_ID_TEST_2_PRESS:

        if (pwm_duty_limit_knob >= (0 + RF_KEY_TEST_DUTY_STEP)) {
            pwm_duty_limit_knob -= RF_KEY_TEST_DUTY_STEP;
        }

        break;

    case RF_KEY_EVENT_ID_TEST_3_PRESS:

        if (pwm_duty_limit_temp <= (MAX_PWM_DUTY - RF_KEY_TEST_DUTY_STEP)) {
            pwm_duty_limit_temp += RF_KEY_TEST_DUTY_STEP;
        }

        break;

    case RF_KEY_EVENT_ID_TEST_4_PRESS:

        if (pwm_duty_limit_temp >= (0 + RF_KEY_TEST_DUTY_STEP)) {
            pwm_duty_limit_temp -= RF_KEY_TEST_DUTY_STEP;
        }

        break;

#endif // #if USE_MY_TEST_433_REMOTE

    default:
        break;
    }
}

void rf_init(void)
{
// MY_DEBUG:
#if USE_MY_TEST_PIN // 测试时使用，在开发板上使用 P01 脚，用于检测rf信号

    P0_PU |= GPIO_P01_PULL_UP(0x01);      // 上拉
    P0_MD0 &= ~(GPIO_P01_MODE_SEL(0x03)); // 输入模式

#else // 实际用到的、非测试时使用的rf信号检测引脚：

    P0_PU |= GPIO_P03_PULL_UP(0x01);      // 上拉
    P0_MD0 &= ~(GPIO_P03_MODE_SEL(0x03)); // 输入模式

#endif // #if USE_MY_TEST_PIN

    // 检测有无433遥控器功能的引脚：
    P1_PU |= GPIO_P11_PULL_UP(0x01);      // 上拉
    P1_MD0 &= ~(GPIO_P11_MODE_SEL(0x03)); // 输入模式

    if (0 == RF_ENABLE_PIN) {
        // 检测脚接了0R电阻到GND，说明有433遥控器的功能
        flag_rf_enable = 1;
    } else {
        // 检测脚未接0R电阻，说明没有433遥控器的功能
        flag_rf_enable = 0;
    }

    if (flag_rf_enable) {
        flash_read(FLASH_START_ADDR, (u8 *)&rf_remote, sizeof(rf_remote));

        rf_learn_step = 1; // 上电后，使能对码功能
    }
}
