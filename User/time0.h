#ifndef _TIME0_H
#define _TIME0_H

#include "include.h"

#include <stdio.h>
#include "adc.h"

extern volatile bit flag_time_comes_during_power_on; // 标志位，开机缓启动期间，调节时间到来

void tmr0_config(void);

#endif
