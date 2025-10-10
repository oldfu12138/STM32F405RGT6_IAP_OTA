/* IAP_diag_and_jump.c —— 直接复制替换或加入你的 IAP 文件 */
#include "IAP.h"

#include "string.h"
#include <stdio.h>
#include "stm32f4xx.h" // for SCB, __set_MSP
#include "cmsis_os.h"

struct MULTI_LONG_CMD_STRUCT data_cmd_long;
extern UART_HandleTypeDef huart1;
ParseStruct   _parse_upload;
ParseUnion    rxdata_union_upload;

BL_State bl_state = BL_IDLE;

uint8_t upload_received = 0;   // 收到UPLOAD标志
uint8_t Erase_received = 0;   // 收到UPLOAD标志
uint8_t data_packet_received = 0; //有一帧新的固件数据收到了，可以写 Flash
uint8_t end_packet_received = 0; //文件传输结束了，Bootloader 可以收尾并跳转 APP。

uint8_t packet_data[1024];//单包最大长度
uint32_t packet_len;//单包最大长度

static uint32_t flashAddr = APP_START_ADDRESS;//BL跳转APP地址

static uint8_t upload_msg[] = "Bootloader : Upload command received\r\n";
static uint8_t erase_msg[]  = "Bootloader : Now I Will Erase APP!\r\n";
static uint8_t jump_msg[]   = "Bootloader : Jump to APP\r\n";


const uint32_t timeout = 3000; // 3s BL 自动退出


typedef void (*pFunction)(void);




static void uart_send_str(const char *s)
{
    HAL_UART_Transmit(&huart1, (uint8_t*)s, strlen(s), HAL_MAX_DELAY);
}

static void print_hex32(const char *label, uint32_t v)
{
    char buf[64];
    sprintf(buf, "%s 0x%08lX\r\n", label, (unsigned long)v);
    uart_send_str(buf);
}

/* 调试函数：打印 APP 向量表前两个字 */
void IAP_PrintAppVector(uint32_t addr)
{
    uint32_t msp = *(__IO uint32_t *)addr;
    uint32_t rst = *(__IO uint32_t *)(addr + 4);

    uart_send_str("=== APP Vector Info ===\r\n");
    print_hex32("APP start addr:", addr);
    print_hex32("  MSP:", msp);
    print_hex32("  ResetHandler:", rst);
    uart_send_str("=======================\r\n");
}

void IAP_ExecuteApp(uint32_t ulAddr_App)
{
    uint32_t msp_val = *(__IO uint32_t *)ulAddr_App;
    uint32_t rst_val = *(__IO uint32_t *)(ulAddr_App + 4);
    pFunction app_reset = (pFunction)rst_val;

    print_hex32("Bootloader : Jump check APP addr:", ulAddr_App);
    print_hex32("  MSP:", msp_val);
    print_hex32("  Reset:", rst_val);

    /* 检查向量表是否合法 */
    if ( ((msp_val & 0x2FFE0000U) == 0x20000000U) &&
         ((rst_val & 0xFF000000U) == 0x08000000U) &&
         (rst_val != 0xFFFFFFFFU) && (msp_val != 0xFFFFFFFFU) )
    {
			uart_send_str("Bootloader : Jump check APP Now...\r\n");

        /* 停止中断 & 系统滴答 */
        __disable_irq();
        SysTick->CTRL = 0;
        SysTick->LOAD = 0;
        SysTick->VAL  = 0;

        /* 关闭外设 (UART、时钟等) */
        HAL_UART_Abort(&huart1);
        HAL_UART_DeInit(&huart1);
        HAL_RCC_DeInit();
        HAL_DeInit();

        /* 设置中断向量表 */
        SCB->VTOR = ulAddr_App;

        /* 设置主堆栈指针 */
        __set_MSP(msp_val);

        /* 跳转 */
        app_reset();
    }
    else
    {
        uart_send_str("地址不合法，跳转失败！\r\n");
				bl_state = BL_STAY;   // 表示停留在 Bootloader
    }
}

// 写 Bin 文件数据到 Flash
FLASH_Status IAP_WriteBin(uint32_t addr, uint8_t *data, uint32_t len)
{
    if (addr < APP_START_ADDRESS || (addr + len) > APP_END_ADDRESS)
        return FLASH_ERROR;

    return FLASH_Write(addr, data, len);
}
static const uint32_t crc32_tab[] = {
    0x00000000, 0x77073096, 0xee0e612c, 0x990951ba, 0x076dc419, 0x706af48f, 0xe963a535, 0x9e6495a3,
    0x0edb8832, 0x79dcb8a4, 0xe0d5e91e, 0x97d2d988, 0x09b64c2b, 0x7eb17cbd, 0xe7b82d07, 0x90bf1d91,
    0x1db71064, 0x6ab020f2, 0xf3b97148, 0x84be41de, 0x1adad47d, 0x6ddde4eb, 0xf4d4b551, 0x83d385c7,
    0x136c9856, 0x646ba8c0, 0xfd62f97a, 0x8a65c9ec, 0x14015c4f, 0x63066cd9, 0xfa0f3d63, 0x8d080df5,
    0x3b6e20c8, 0x4c69105e, 0xd56041e4, 0xa2677172, 0x3c03e4d1, 0x4b04d447, 0xd20d85fd, 0xa50ab56b,
    0x35b5a8fa, 0x42b2986c, 0xdbbbc9d6, 0xacbcf940, 0x32d86ce3, 0x45df5c75, 0xdcd60dcf, 0xabd13d59,
    0x26d930ac, 0x51de003a, 0xc8d75180, 0xbfd06116, 0x21b4f4b5, 0x56b3c423, 0xcfba9599, 0xb8bda50f,
    0x2802b89e, 0x5f058808, 0xc60cd9b2, 0xb10be924, 0x2f6f7c87, 0x58684c11, 0xc1611dab, 0xb6662d3d,
    0x76dc4190, 0x01db7106, 0x98d220bc, 0xefd5102a, 0x71b18589, 0x06b6b51f, 0x9fbfe4a5, 0xe8b8d433,
    0x7807c9a2, 0x0f00f934, 0x9609a88e, 0xe10e9818, 0x7f6a0dbb, 0x086d3d2d, 0x91646c97, 0xe6635c01,
    0x6b6b51f4, 0x1c6c6162, 0x856530d8, 0xf262004e, 0x6c0695ed, 0x1b01a57b, 0x8208f4c1, 0xf50fc457,
    0x65b0d9c6, 0x12b7e950, 0x8bbeb8ea, 0xfcb9887c, 0x62dd1ddf, 0x15da2d49, 0x8cd37cf3, 0xfbd44c65,
    0x4db26158, 0x3ab551ce, 0xa3bc0074, 0xd4bb30e2, 0x4adfa541, 0x3dd895d7, 0xa4d1c46d, 0xd3d6f4fb,
    0x4369e96a, 0x346ed9fc, 0xad678846, 0xda60b8d0, 0x44042d73, 0x33031de5, 0xaa0a4c5f, 0xdd0d7cc9,
    0x5005713c, 0x270241aa, 0xbe0b1010, 0xc90c2086, 0x5768b525, 0x206f85b3, 0xb966d409, 0xce61e49f,
    0x5edef90e, 0x29d9c998, 0xb0d09822, 0xc7d7a8b4, 0x59b33d17, 0x2eb40d81, 0xb7bd5c3b, 0xc0ba6cad,
    0xedb88320, 0x9abfb3b6, 0x03b6e20c, 0x74b1d29a, 0xead54739, 0x9dd277af, 0x04db2615, 0x73dc1683,
    0xe3630b12, 0x94643b84, 0x0d6d6a3e, 0x7a6a5aa8, 0xe40ecf0b, 0x9309ff9d, 0x0a00ae27, 0x7d079eb1,
    0xf00f9344, 0x8708a3d2, 0x1e01f268, 0x6906c2fe, 0xf762575d, 0x806567cb, 0x196c3671, 0x6e6b06e7,
    0xfed41b76, 0x89d32be0, 0x10da7a5a, 0x67dd4acc, 0xf9b9df6f, 0x8ebeeff9, 0x17b7be43, 0x60b08ed5,
    0xd6d6a3e8, 0xa1d1937e, 0x38d8c2c4, 0x4fdff252, 0xd1bb67f1, 0xa6bc5767, 0x3fb506dd, 0x48b2364b,
    0xd80d2bda, 0xaf0a1b4c, 0x36034af6, 0x41047a60, 0xdf60efc3, 0xa867df55, 0x316e8eef, 0x4669be79,
    0xcb61b38c, 0xbc66831a, 0x256fd2a0, 0x5268e236, 0xcc0c7795, 0xbb0b4703, 0x220216b9, 0x5505262f,
    0xc5ba3bbe, 0xb2bd0b28, 0x2bb45a92, 0x5cb36a04, 0xc2d7ffa7, 0xb5d0cf31, 0x2cd99e8b, 0x5bdeae1d,
    0x9b64c2b0, 0xec63f226, 0x756aa39c, 0x026d930a, 0x9c0906a9, 0xeb0e363f, 0x72076785, 0x05005713,
    0x95bf4a82, 0xe2b87a14, 0x7bb12bae, 0x0cb61b38, 0x92d28e9b, 0xe5d5be0d, 0x7cdcefb7, 0x0bdbdf21,
    0x86d3d2d4, 0xf1d4e242, 0x68ddb3f8, 0x1fda836e, 0x81be16cd, 0xf6b9265b, 0x6fb077e1, 0x18b74777,
    0x88085ae6, 0xff0f6a70, 0x66063bca, 0x11010b5c, 0x8f659eff, 0xf862ae69, 0x616bffd3, 0x166ccf45,
    0xa00ae278, 0xd70dd2ee, 0x4e048354, 0x3903b3c2, 0xa7672661, 0xd06016f7, 0x4969474d, 0x3e6e77db,
    0xaed16a4a, 0xd9d65adc, 0x40df0b66, 0x37d83bf0, 0xa9bcae53, 0xdebb9ec5, 0x47b2cf7f, 0x30b5ffe9,
    0xbdbdf21c, 0xcabac28a, 0x53b39330, 0x24b4a3a6, 0xbad03605, 0xcdd70693, 0x54de5729, 0x23d967bf,
    0xb3667a2e, 0xc4614ab8, 0x5d681b02, 0x2a6f2b94, 0xb40bbe37, 0xc30c8ea1, 0x5a05df1b, 0x2d02ef8d};

/**
 * crc32计算函数
 */
uint32_t crc_crc32(uint32_t crc, const uint8_t *buf, uint32_t size)
{
    for (uint32_t i = 0; i < size; i++)
    {
        crc = crc32_tab[(crc ^ buf[i]) & 0xff] ^ (crc >> 8);
    }

    return crc;
}


/**
 * 命令通用函数，包含6个32位参数
 */
void Send_CMD_LONG(uint16_t cmd_id, float cm1, float cm2, uint32_t cm3, uint32_t cm4, int32_t cm5, int32_t cm6)
{
    uint32_t check_crc = 0;

    data_cmd_long.header1 = 0x55;
    data_cmd_long.header2 = 0xaa;
    data_cmd_long.id = cmd_id;
    data_cmd_long.length = sizeof(data_cmd_long) - 10;

    data_cmd_long.param1 = cm1;
    data_cmd_long.param2 = cm2;
    data_cmd_long.param3 = cm3;
    data_cmd_long.param4 = cm4;
    data_cmd_long.param5 = cm5;
    data_cmd_long.param6 = cm6;

    int len = sizeof(data_cmd_long) - 4;
    check_crc = 1;
    data_cmd_long.check_crc = crc_crc32(check_crc, (uint8_t *)(&data_cmd_long), len);
		HAL_UART_Transmit(&huart1, (uint8_t *)&data_cmd_long, sizeof(data_cmd_long), 100);
}
void data_extraction(void)
{
		if(_parse_upload.id==0x42)//进入BL
    {
        upload_received = 1;
				bl_state = BL_IDLE;          // 重新进入空闲，跑BL_HandleIdle()
				Send_CMD_LONG(_parse_upload.id,0,0,0,0,0,0);
    }
		if(_parse_upload.id==0x4D)//擦APP
    {
        Erase_received = 1;
    }
		if (_parse_upload.id == 0x88) // 写数据包
    {
        // 保存到临时缓冲
        memcpy(packet_data, rxdata_union_upload.payload, _parse_upload.length);
        packet_len = _parse_upload.length;
        data_packet_received = 1; // 标志有新数据可写Flash
				Send_CMD_LONG(_parse_upload.id,0,0,0,0,0,0);
    }
    if (_parse_upload.id == 0x99) // 文件结束标志（可以定义）
    {
        end_packet_received = 1;
				Send_CMD_LONG(_parse_upload.id,0,0,0,0,0,0);
    }

}


/**
 * 解码状态机
 */
//解码函数
uint32_t crcAccum_upload=1;
void imu_rx(unsigned char data) {

    switch (_parse_upload.state) {
        case IMU_PARSE_STATE_WAIT_SYNC1:
            if (data == 0xAA)
            {
                _parse_upload.state = IMU_PARSE_STATE_WAIT_SYNC2;
                crcAccum_upload=1;
                crcAccum_upload = crc_crc32(crcAccum_upload,(uint8_t*)&data,1);
            }
            break;
        case IMU_PARSE_STATE_WAIT_SYNC2:
            if (data == 0x55)
            {
                crcAccum_upload = crc_crc32(crcAccum_upload,(uint8_t*)&data,1);
                _parse_upload.state = IMU_PARSE_STATE_WAIT_ID1;
            }
            else if (data == 0xAA)
            {
                _parse_upload.state = IMU_PARSE_STATE_WAIT_SYNC2;
                crcAccum_upload=1;
                crcAccum_upload = crc_crc32(crcAccum_upload,(uint8_t*)&data,1);
            }
            else
                _parse_upload.state = IMU_PARSE_STATE_WAIT_SYNC1;
            break;
        case IMU_PARSE_STATE_WAIT_ID1:
            _parse_upload.id_temp = data;
            crcAccum_upload = crc_crc32(crcAccum_upload,(uint8_t*)&data,1);
            _parse_upload.state = IMU_PARSE_STATE_WAIT_ID;
            break;

        case IMU_PARSE_STATE_WAIT_ID:
            _parse_upload.id =data<<8 | _parse_upload.id_temp;
            crcAccum_upload = crc_crc32(crcAccum_upload,(uint8_t*)&data,1);

            _parse_upload.state = IMU_PARSE_STATE_WAIT_LENGTH1;
            break;

        case IMU_PARSE_STATE_WAIT_LENGTH1:
            _parse_upload.length_temp = data;

            crcAccum_upload = crc_crc32(crcAccum_upload,(uint8_t*)&data,1);
            _parse_upload.state = IMU_PARSE_STATE_WAIT_LENGTH2;

            break;


        case IMU_PARSE_STATE_WAIT_LENGTH2:
            _parse_upload.length =data<<8 | _parse_upload.length_temp;

            crcAccum_upload = crc_crc32(crcAccum_upload,(uint8_t*)&data,1);
            if (_parse_upload.length > 0 && _parse_upload.length<10000) {
                _parse_upload.count = 0;
                _parse_upload.state = IMU_PARSE_STATE_PAYLOAD;
            }
            else
            {
                _parse_upload.state = IMU_PARSE_STATE_WAIT_SYNC1;
            }
            break;


        case IMU_PARSE_STATE_PAYLOAD:
            *((char *)(rxdata_union_upload.payload) + _parse_upload.count) = data;
            crcAccum_upload = crc_crc32(crcAccum_upload,(uint8_t*)&data,1);
            if (++_parse_upload.count == _parse_upload.length)
                _parse_upload.state = IMU_PARSE_STATE_CHECK1;
            break;

        case IMU_PARSE_STATE_CHECK1:

                _parse_upload.check_temp1 = data;
                _parse_upload.state = IMU_PARSE_STATE_CHECK2;
                break;

        case IMU_PARSE_STATE_CHECK2:
                _parse_upload.check_temp2 = data;
                _parse_upload.state = IMU_PARSE_STATE_CHECK3;
                break;
        case IMU_PARSE_STATE_CHECK3:
                _parse_upload.check_temp3 = data;
                _parse_upload.state = IMU_PARSE_STATE_CHECK4;
                break;
        case IMU_PARSE_STATE_CHECK4:

                _parse_upload.check = (data<<24) | (_parse_upload.check_temp3<<16)|(_parse_upload.check_temp2<<8)|(_parse_upload.check_temp1);


                 if (_parse_upload.check == crcAccum_upload)
                 {
                   data_extraction();
                 }

                    _parse_upload.state = IMU_PARSE_STATE_WAIT_SYNC1;
                 break;

            default:
                break;
      }

}
// 等待 UPLOAD
static void BL_HandleIdle(uint32_t *start_tick, uint32_t *last_print_tick)
{
    uint32_t now = osKernelGetTickCount();

    // 每隔 500ms 打印一次提示
    if ((now - *last_print_tick) >= 500)
    {
        const char msg[] = "Bootloader : STM32_MCU_UPLOAD\r\n";
        HAL_UART_Transmit(&huart1, (uint8_t*)msg, sizeof(msg)-1, HAL_MAX_DELAY);
        *last_print_tick = now;
				

    }

    // 收到UPLOAD命令 -> 进入UPLOAD状态
    if (upload_received)
    {
        HAL_UART_Transmit(&huart1, upload_msg, sizeof(upload_msg)-1, HAL_MAX_DELAY);
        bl_state = BL_UPLOAD_OK;
        upload_received = 0;
				
        return;
    }

    // 超时3s没收到UPLOAD -> 跳转APP
    if ((now - *start_tick) >= 3000)
    {
        HAL_UART_Transmit(&huart1, jump_msg, sizeof(jump_msg)-1, HAL_MAX_DELAY);
        IAP_ExecuteApp(APP_START_ADDRESS);
			 // 关键：防止重复尝试跳转
				bl_state = BL_STAY; // ?? 只尝试一次，失败则停留在BL
    }
}

// ERASE
static void BL_HandleUpload(void)
{
    if (Erase_received)
    {
			
        HAL_UART_Transmit(&huart1, erase_msg, sizeof(erase_msg)-1, HAL_MAX_DELAY);

        if (FLASH_EraseApp() == FLASH_OK)
        {
            uint8_t ok[] = "Bootloader : Erase APP OK! Send new APP...\r\n";
            HAL_UART_Transmit(&huart1, ok, sizeof(ok)-1, HAL_MAX_DELAY);
            bl_state = BL_ERASE_OK;
									Send_CMD_LONG(_parse_upload.id,0,0,0,0,0,0);
        }
        else
        {
            uint8_t err[] = "Bootloader : Erase APP failed!\r\n";
            HAL_UART_Transmit(&huart1, err, sizeof(err)-1, HAL_MAX_DELAY);
        }
        Erase_received = 0;
    }
}

//接收数据,APP升级
static void BL_HandleErase(void)
{
    if (data_packet_received)
    {
        IAP_WriteBin(flashAddr, packet_data, packet_len);
        flashAddr += packet_len;
        data_packet_received = 0;
        bl_state = BL_WRITING;
    }
}

// 写入数据中
static void BL_HandleWriting(void)
{
    if (data_packet_received)
    {
        IAP_WriteBin(flashAddr, packet_data, packet_len);
        flashAddr += packet_len;
        data_packet_received = 0;
    }
    if (end_packet_received)
    {
        uint8_t done[] = "Bootloader : Update finished, rebooting...\r\n";
        HAL_UART_Transmit(&huart1, done, sizeof(done)-1, HAL_MAX_DELAY);
        bl_state = BL_FINISHED;
    }
}

// 升级完成，跳转 APP
static void BL_HandleFinished(void)
{
    IAP_ExecuteApp(APP_START_ADDRESS);
}
void Bootloader_Task_Function(void)
{
    uint32_t start_tick = osKernelGetTickCount();
    uint32_t last_print_tick = start_tick;

    for (;;)
    {
        // 1. 串口数据解析
        while (ring_available(0))
        {
            uint8_t data = ring_read(0);
            imu_rx(data);   // 协议解码
        }

        // 2. 根据状态机处理
        switch (bl_state)
        {
				//------------------------------------BL_IDLE状态
				//默认进入BL函数,
				//		3s内持续打印 Bootloader : STM32_MCU_UPLOAD\r\n 
				//				3s内收到id==0x42帧   
				//						BL_IDLE -> 进入 BL_UPLOAD_OK状态     
				//						打印"Bootloader : Upload command received\r\n";	
				//						回复Send_CMD_LONG(_parse_upload.id,0,0,0,0,0,0);
			  //			超时 （3s没收到id==0x42帧）
				//						BL_IDLE -> 跳转APP
				//						打印"Bootloader : Jump to APP\r\n";
				//								跳转 APP失败
				//								停留在 Bootloader，不再进入 BL_HandleIdle
        case BL_IDLE:      BL_HandleIdle(&start_tick, &last_print_tick);      break;
				//------------------------------------BL_IDLE状态
					
					
					
				//------------------------------------BL_UPLOAD_OK状态  
				//收到id==0x4D帧  
				//		进入擦除函数
			  //				擦除成功    
				//								回复Send_CMD_LONG(_parse_upload.id,0,0,0,0,0,0);    
				//								打印  "Bootloader : Erase APP OK! Send new APP...\r\n";  
				//								进入 BL_HandleErase 状态
			  //				擦除失败 	
				//								不回复Send_CMD_LONG	  														   
				//								打印  "Bootloader : Erase APP failed!\r\n";
			  //没收到id==0x4D帧
				//		持续等待
        case BL_UPLOAD_OK: BL_HandleUpload();            											break;
				//------------------------------------BL_UPLOAD_OK状态  
				
				
					
				//------------------------------------BL_HandleErase 状态				  0x08008000UL地址  开始
			  //收到 id == 0x88 
				//		写入第一包数据 
				//		回复Send_CMD_LONG(_parse_upload.id,0,0,0,0,0,0); 
				//		进入BL_WRITING状态 
        case BL_ERASE_OK:  BL_HandleErase();             											break;
				//------------------------------------BL_HandleErase 状态				  0x08008000UL地址  开始
				
				
				
				//------------------------------------BL_WRITING状态 							0x08008000UL+第一包地址 开始
				//收到 id == 0x88写入数据 
				//		回复Send_CMD_LONG(_parse_upload.id,0,0,0,0,0,0);
				//收到 id == 0x99结束写入 
				//		回复Send_CMD_LONG(_parse_upload.id,0,0,0,0,0,0);  
				//		打印 "Bootloader : Update finished, rebooting...\r\n";  
				//		进入BL_FINISHED状态
        case BL_WRITING:   BL_HandleWriting();           											break;
				//------------------------------------BL_WRITING状态 							0x08008000UL+第一包地址 开始
				
				
				
				//------------------------------------BL_FINISHED状态
				//升级完成，跳转 APP
				//跳转 APP失败--停留在 Bootloader，不再进入 BL_HandleIdle
        case BL_FINISHED:  BL_HandleFinished();          											return;
				//------------------------------------BL_FINISHED状态
				
				//------------------------------------BL_STAY状态
				case BL_STAY:       // 停留在 Bootloader，不再进入 BL_HandleIdle
					// 只保持心跳提示，不再尝试跳转 APP
					if ((osKernelGetTickCount() - last_print_tick) >= 1000) {
							const char msg[] = "Bootloader : Stay in BL, waiting new command...\r\n";
							HAL_UART_Transmit(&huart1, (uint8_t*)msg, sizeof(msg)-1, HAL_MAX_DELAY);
							last_print_tick = osKernelGetTickCount();
					}
					break;
				//------------------------------------BL_STAY状态
					
					
        default: break;
        }

        osDelay(5);
    }
}



