#ifndef  __IAP_H_
#define  __IAP_H_

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "Flash.h"
#include "stm32f4xx_hal.h"
typedef void (* iapfun)(void);     //定义一个函数指针(指向一个返回为空形参为空的函数)
#define APP_Start			0x08008000  	//这是APP开始位置
#define IMU_PARSE_STATE_SYNC1_ID      0xAA
#define IMU_PARSE_STATE_SYNC2_ID      0x55

#pragma pack(push) //保存对齐状态
#pragma pack(1)    //设定为1字节对齐
typedef enum {
    IMU_PARSE_STATE_WAIT_SYNC1=0,
    IMU_PARSE_STATE_WAIT_SYNC2,
    IMU_PARSE_STATE_WAIT_ID1,
    IMU_PARSE_STATE_WAIT_ID,
    IMU_PARSE_STATE_WAIT_LENGTH1,
    IMU_PARSE_STATE_WAIT_LENGTH2,
    IMU_PARSE_STATE_PAYLOAD,
    IMU_PARSE_STATE_CHECK1,
    IMU_PARSE_STATE_CHECK2,
    IMU_PARSE_STATE_CHECK3,
    IMU_PARSE_STATE_CHECK4
} imu_parse_state_t; 

struct  MULTI_LONG_CMD_STRUCT
{
uint8_t header1;    
uint8_t header2;
uint16_t id;
uint16_t length;
float param1;
float param2;
uint32_t param3;
uint32_t param4;
int32_t param5;
int32_t param6;
uint32_t check_crc;
}__attribute__((packed));

typedef struct {
    volatile unsigned char state;
    volatile unsigned int count;
    volatile unsigned int id;
    volatile unsigned int length;
    volatile uint32_t check;
    volatile unsigned char id_temp;
    volatile unsigned char length_temp;
    volatile unsigned char check_temp1;
    volatile unsigned char check_temp2;
    volatile unsigned char check_temp3;
    volatile unsigned char check_temp4;

} ParseStruct;
// === 状态机定义 ===
typedef enum {
    BL_IDLE = 0,        // 等待 UPLOAD
    BL_UPLOAD_OK,       // 收到 UPLOAD，等待 ERASE
    BL_ERASE_OK,        // 收到 ERASE，等待数据
    BL_WRITING,         // 接收数据写 Flash
    BL_FINISHED,        // 升级完成
	  BL_STAY         	  // 新增：跳转失败，停在 Bootloader
} BL_State;
typedef struct CMD_ACK_PAYLOAD  
{
uint32_t command;
uint32_t result;
}CMD_ACK_PAYLOAD;

typedef union 
{ 
  CMD_ACK_PAYLOAD CMD_ACK_DATA;
  unsigned char payload[1000]; 
}ParseUnion;

/**
 * 命令通用结构体
 */
typedef struct  
{
uint8_t header1;    
uint8_t header2;
uint16_t id;
uint16_t length;
float param1;
float param2;
uint32_t param3;
uint32_t param4;
int32_t param5;
int32_t param6;
uint32_t check_crc;
}MULTI_LONG_CMD_STRUCT;

#pragma pack(pop)//恢复对齐状态
void imu_rx(uint8_t data);
void IAP_ExecuteApp(uint32_t ulAddr_App);
void Bootloader_Task_Function(void);

static void BL_HandleIdle(uint32_t *start_tick, uint32_t *last_print_tick);
static void BL_HandleUpload(void);
static void BL_HandleErase(void);
static void BL_HandleWriting(void);
static void BL_HandleFinished(void);

// 升级写入函数
FLASH_Status IAP_WriteBin(uint32_t addr, uint8_t *data, uint32_t len);

#endif
/********************************************************
  End Of File
********************************************************/
