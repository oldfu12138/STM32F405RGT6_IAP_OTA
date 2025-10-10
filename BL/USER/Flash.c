#include "Flash.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_flash.h"
#include "stm32f4xx_hal_flash_ex.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

// 兼容 HAL 版本，如果没有定义 ART 宏就自己定义
#ifndef __HAL_FLASH_ART_DISABLE
#define __HAL_FLASH_ART_DISABLE()  (FLASH->ACR &= ~FLASH_ACR_ARTEN)
#endif
#ifndef __HAL_FLASH_ART_ENABLE
#define __HAL_FLASH_ART_ENABLE()   (FLASH->ACR |= FLASH_ACR_ARTEN)
#endif

// ========== 内部函数：地址 → 扇区号 ==========
uint32_t FLASH_GetSector(uint32_t Address)
{
    if (Address < 0x08004000) return FLASH_SECTOR_0;   // 16 KB
    else if (Address < 0x08008000) return FLASH_SECTOR_1; // 16 KB
    else if (Address < 0x0800C000) return FLASH_SECTOR_2; // 16 KB
    else if (Address < 0x08010000) return FLASH_SECTOR_3; // 16 KB
    else if (Address < 0x08020000) return FLASH_SECTOR_4; // 64 KB
    else if (Address < 0x08040000) return FLASH_SECTOR_5; // 128 KB
    else if (Address < 0x08060000) return FLASH_SECTOR_6;
    else if (Address < 0x08080000) return FLASH_SECTOR_7;
    else if (Address < 0x080A0000) return FLASH_SECTOR_8;
    else if (Address < 0x080C0000) return FLASH_SECTOR_9;
    else if (Address < 0x080E0000) return FLASH_SECTOR_10;
    else return FLASH_SECTOR_11;
}

// 擦除一个扇区
FLASH_Status FLASH_EraseSector(uint32_t SectorAddress)
{
    HAL_StatusTypeDef status;
    FLASH_EraseInitTypeDef EraseInitStruct;
    uint32_t SectorError = 0;

    uint32_t sector = FLASH_GetSector(SectorAddress);

    HAL_FLASH_Unlock();

    EraseInitStruct.TypeErase    = FLASH_TYPEERASE_SECTORS;
    EraseInitStruct.Sector       = sector;
    EraseInitStruct.NbSectors    = 1;
    EraseInitStruct.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    status = HAL_FLASHEx_Erase(&EraseInitStruct, &SectorError);

    HAL_FLASH_Lock();

    return (status == HAL_OK) ? FLASH_OK : FLASH_ERROR;
}

// 擦除 APP 区域
// 擦除 APP 区域（逐扇区，适合 FreeRTOS）
FLASH_Status FLASH_EraseApp(void)
{
    uint32_t addr = APP_START_ADDRESS;
    uint32_t end  = APP_END_ADDRESS;

    HAL_FLASH_Unlock();
    taskENTER_CRITICAL();

    while (addr < end)
    {
        FLASH_EraseInitTypeDef EraseInitStruct;
        uint32_t SectorError = 0;
        uint32_t sector = FLASH_GetSector(addr);

        EraseInitStruct.TypeErase    = FLASH_TYPEERASE_SECTORS;
        EraseInitStruct.Sector       = sector;
        EraseInitStruct.NbSectors    = 1;    // ?? 每次只擦一个
        EraseInitStruct.VoltageRange = FLASH_VOLTAGE_RANGE_3;

        if (HAL_FLASHEx_Erase(&EraseInitStruct, &SectorError) != HAL_OK)
        {
            HAL_FLASH_Lock();
            taskEXIT_CRITICAL();
            return FLASH_ERROR;
        }

        // 根据 sector 号，跳到下一个扇区地址
        switch(sector)
        {
            case FLASH_SECTOR_0: addr = 0x08004000; break;
            case FLASH_SECTOR_1: addr = 0x08008000; break;
            case FLASH_SECTOR_2: addr = 0x0800C000; break;
            case FLASH_SECTOR_3: addr = 0x08010000; break;
            case FLASH_SECTOR_4: addr = 0x08020000; break;
            case FLASH_SECTOR_5: addr = 0x08040000; break;
            case FLASH_SECTOR_6: addr = 0x08060000; break;
            case FLASH_SECTOR_7: addr = 0x08080000; break;
            case FLASH_SECTOR_8: addr = 0x080A0000; break;
            case FLASH_SECTOR_9: addr = 0x080C0000; break;
            case FLASH_SECTOR_10: addr = 0x080E0000; break;
            case FLASH_SECTOR_11: addr = 0x08100000; break;
            default: addr = end; break;
        }
    }

    HAL_FLASH_Lock();
    taskEXIT_CRITICAL();

    return FLASH_OK;
}




// 写入数据 (按 word 写)
FLASH_Status FLASH_Write(uint32_t Addr, uint8_t *pData, uint32_t Len)
{
    HAL_StatusTypeDef status;
    uint32_t i = 0;

    HAL_FLASH_Unlock();

    while (i < Len)
    {
        uint32_t data32 = 0xFFFFFFFF;
        memcpy(&data32, &pData[i], (Len - i >= 4) ? 4 : (Len - i));

        status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, Addr, data32);
        if (status != HAL_OK)
        {
            HAL_FLASH_Lock();
            return FLASH_ERROR;
        }

        Addr += 4;
        i += 4;
    }

    HAL_FLASH_Lock();
    return FLASH_OK;
}

// 读 1 字节
uint8_t FLASH_ReadByte(uint32_t Addr)
{
    return *(__IO uint8_t*)Addr;
}

// 读 2 字节
uint16_t FLASH_ReadHalfWord(uint32_t Addr)
{
    return *(__IO uint16_t*)Addr;
}

// 读 4 字节
uint32_t FLASH_ReadWord(uint32_t Addr)
{
    return *(__IO uint32_t*)Addr;
}

// 读 N 个字节
void FLASH_ReadNByte(uint32_t Addr, uint8_t *pBuff, uint32_t Len)
{
    for (uint32_t i = 0; i < Len; i++)
    {
        pBuff[i] = FLASH_ReadByte(Addr + i);
    }
}
