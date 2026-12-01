#ifndef __APP_TIME0_H__
#define __APP_TIME0_H__

#include "include.h"

#include <stdio.h>
#include "adc.h"

extern volatile bit flag_time_comes_during_power_on; // 标志位，开机缓启动期间，调节时间到来

void tmr0_config(void);

#endif
