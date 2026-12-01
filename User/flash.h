#ifndef __APP_FLASH_H__
#define __APP_FLASH_H__

#include "user_config.h"
#include "include.h"

#define FLASH_START_ADDR (0x00) // 起始地址128byte对齐

void flash_sector_erase(u8 addr);
void flash_program(u8 addr, u8 *p_data, u8 len);
void flash_read(u8 addr, u8 *p_data, u8 len);

#endif