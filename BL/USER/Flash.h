#ifndef __FLASH_H
#define __FLASH_H

#include "stm32f4xx_hal.h"

// 返回状态
typedef enum {
    FLASH_OK = 0,
    FLASH_ERROR
} FLASH_Status;

// Bootloader / APP 地址范围
#define BOOT_START_ADDRESS   0x08000000UL
#define BOOT_END_ADDRESS     0x08008000UL

#define APP_START_ADDRESS    0x08008000UL
#define APP_END_ADDRESS      0x080C0000UL   

// ========== API ==========

// 地址 -> 扇区号
uint32_t FLASH_GetSector(uint32_t Address);

// 擦除一个扇区
FLASH_Status FLASH_EraseSector(uint32_t SectorAddress);

// 擦除 APP 区域
FLASH_Status FLASH_EraseApp(void);

// 写数据到 Flash
FLASH_Status FLASH_Write(uint32_t Addr, uint8_t *pData, uint32_t Len);

// 读数据
uint8_t  FLASH_ReadByte(uint32_t Addr);
uint16_t FLASH_ReadHalfWord(uint32_t Addr);
uint32_t FLASH_ReadWord(uint32_t Addr);
void     FLASH_ReadNByte(uint32_t Addr, uint8_t *pBuff, uint32_t Len);

#endif
