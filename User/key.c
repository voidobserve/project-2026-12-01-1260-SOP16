#include "key.h"

enum
{
    KEY_SCAN_STATUS_NONE = 0,       // 无特殊状态
    KEY_SCAN_STATUS_TO_NOTIFY,      // 发送按键消息
    KEY_SCAN_STATUS_TO_END_OF_SCAN, // 按键扫描结束，进行收尾处理
};

static volatile u8 key_active_cnt = 0; // 按键是否有效的计数值

//=======================================================//
// 按键扫描函数: 扫描所有注册的按键驱动
//=======================================================//
xdata volatile struct key_driver_param *key_scan_param; // 要让指针指向xdata区域的全局变量，需要同样将指针变为全局变量
void key_scan(void *_scan_para)
{

#if 1
    u8 key_event = KEY_EVENT_NONE; // 存放待发送的按键事件
    u8 cur_key_value = NO_KEY;     // 存放待发送的按键键值
    u8 key_value = NO_KEY;

    key_scan_param = (struct key_driver_param *)_scan_para;

    // 如果扫描时间未到来，不执行按键扫描
    if (key_scan_param->cur_scan_times < key_scan_param->scan_times) {
        return;
    }

    key_scan_param->cur_scan_times = 0; // 清空扫描时间

    cur_key_value = key_scan_param->get_value(); // 调用用户自定义的获取键值函数

    // 判断按键是否有效
    if (cur_key_value != NO_KEY) {
        key_active_cnt = 35; // 35*10Ms
    } else if (key_active_cnt) {
        key_active_cnt--;
    }

    //===== 按键消抖处理
    if (cur_key_value != key_scan_param->filter_value && key_scan_param->filter_time) {
        // 当前按键值与上一次按键值如果不相等, 重新消抖处理, 注意filter_time != 0;
        key_scan_param->filter_cnt = 0;               // 消抖次数清0, 重新开始消抖
        key_scan_param->filter_value = cur_key_value; // 记录上一次的按键值
        return;                                       // 第一次检测, 返回不做处理
    }

    // 当前按键值与上一次按键值相等, filter_cnt开始累加;
    if (key_scan_param->filter_cnt < key_scan_param->filter_time) {
        key_scan_param->filter_cnt++;
        return;
    }

    //===== 按键消抖结束, 开始判断按键类型(单击, 双击, 长按, 多击, HOLD, (长按/HOLD)抬起)
    if (cur_key_value != key_scan_param->last_key) {
        /*
            如果当前的键值为空，上一次的键值又与当前的键值不一样，说明按键松开
            cur_key = NO_KEY; last_key = valid_key -> 按键被抬起
        */

        if (cur_key_value == NO_KEY) {
            if (key_scan_param->press_cnt >= key_scan_param->long_time) { // 长按/HOLD状态之后被按键抬起;
                key_event = KEY_EVENT_UP;
                key_value = key_scan_param->last_key;
                goto _notify; // 发送抬起消息
            }

            {
                key_scan_param->click_delay_cnt = 1; // 按键等待下次连击延时开始
            }
        } else {
            /*
                如果当前的键值不为空，上一次的键值又与当前的键值不一样，说明按键按下
                cur_key = valid_key, last_key = NO_KEY -> 按键被按下
            */
            key_scan_param->press_cnt = 1; // 用于判断long和hold事件的计数器重新开始计时;
            if (cur_key_value !=
                key_scan_param->notify_value) { // 第一次单击/连击时按下的是不同按键, 单击次数重新开始计数
                key_scan_param->click_cnt = 1;
                key_scan_param->notify_value = cur_key_value;

                /* 按下瞬间就发 PRESS，动作不用等松手。
                   走 _notify 会顺手把 click_cnt / notify_value 清掉，等于不再产生 CLICK；
                   这是有意的：单次动作已经在 PRESS 时做完，避免按一次动两次。
                   LONG / HOLD / UP 不依赖这两个量，照旧工作。 */
                key_event = KEY_EVENT_PRESS;
                key_value = cur_key_value;
                goto _notify;
            } else {
                key_scan_param->click_cnt++; // 单击次数累加
            }
        }

        goto _scan_end; // 返回, 等待延时时间到
    } else {
        /*
            如果当前获取的键值与上次获取的键值一样，说明按键在长按或是按键未按下
            cur_key = last_key -> 没有按键按下/按键长按(HOLD)
        */
        if (cur_key_value == NO_KEY) {
            // last_key = NO_KEY; cur_key = NO_KEY -> 没有按键按下
            if (key_scan_param->click_cnt > 0) { // 有按键需要消息需要处理

                // 如果只响应单击事件，可以在这里添加/修改功能

                if (key_scan_param->click_delay_cnt > key_scan_param->click_delay_time) { // 按键被抬起后延时到
                    // TODO: 在此可以添加任意多击事件
                    {
                        key_event = KEY_EVENT_CLICK; // 单击
                    }
                    key_value = key_scan_param->notify_value;

                    goto _notify;
                } else { // 按键抬起后等待下次延时时间未到
                    key_scan_param->click_delay_cnt++;
                    goto _scan_end; // 按键抬起后延时时间未到, 返回
                }
            } else {
                goto _scan_end; // 没有按键需要处理
            }
        } else {
            // last_key = valid_key; cur_key = valid_key, press_cnt累加用于判断long和hold
            if (key_scan_param->press_cnt < 255) {
                key_scan_param->press_cnt++;
            }

            if (key_scan_param->press_cnt == key_scan_param->long_time) {
                key_event = KEY_EVENT_LONG;

            } else if (key_scan_param->press_cnt == key_scan_param->hold_time) {
                key_event = KEY_EVENT_HOLD;
                key_scan_param->press_cnt = key_scan_param->long_time; // 下一次scan_para->press_cnt++,还是会进入到这里
            } else {
                goto _scan_end; // press_cnt没到长按和HOLD次数, 返回
            }

            // press_cnt没到长按和HOLD次数, 发消息
            key_value = cur_key_value;
            goto _notify;
        }
    }

_notify:

    {
        {
            key_scan_param->click_cnt = 0;         // 按下次数清0
            key_scan_param->notify_value = NO_KEY; // 在延时的待发送按键值清零

            key_scan_param->latest_key_val = key_value;   // 存放得到的按键键值
            key_scan_param->latest_key_event = key_event; // 存放得到的按键事件
        }
    }

_scan_end:
    key_scan_param->last_key = cur_key_value;
    return;
#endif
}
