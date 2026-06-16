#include "calibration.h"
#include <string.h>

/* ---- Flash 存储 ----
   STM32F030x6: 32KB Flash, 每页1KB, 共32页
   最后一页(page 31) 起始地址: 0x08007C00
   存储布局(9字节):
     字节0:     magic_ok  (0xA5=有效)
     字节1-4:   slope     (float)
     字节5-8:   zero_adc  (float)
   ------------------------------- */

#define FLASH_PAGE_SIZE   1024U
#define CAL_FLASH_ADDR    (0x08000000U + 32U * FLASH_PAGE_SIZE - FLASH_PAGE_SIZE)
#define CAL_MAGIC_OK      0xA5U

/* ---- Flash 底层操作 ---- */

static void Flash_ErasePage(uint32_t addr)
{
    HAL_FLASH_Unlock();
    FLASH_PageErase(addr);
    HAL_FLASH_Lock();
}

static void Flash_WriteWord(uint32_t addr, uint32_t data)
{
    HAL_FLASH_Unlock();
    HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr, data);
    HAL_FLASH_Lock();
}

/* ---- 从Flash加载 ---- */
//这个加载就是要从flash中去取出校准的斜率和截距，那么他的返回值类型是cal

CalData Cal_Load(void)
{
	CalData cal;
	memset(&cal,0,sizeof(cal));//首先要先把这个要传出去的变量给清空，防止干扰到后续的计算
	
	uint8_t *p = (uint8_t *)CAL_FLASH_ADDR;//把这个指针指向flash内存的最后一页，由于flash是按页擦除，所以虽然这里用不了这么多，那也没办法
	cal.magic_ok = p[0];//这是给magic赋值，从之前存在flash中的值去读取
	if(cal.magic_ok !=CAL_MAGIC_OK)//证明之前是还没校准
	{
		return cal;//其实就是啥都没有
	}
	 memcpy(&cal.slope,    &p[1], sizeof(float));
    memcpy(&cal.zero_adc, &p[5], sizeof(float));

    return cal;
}


/* ---- 存入Flash ---- */

void Cal_Save(const CalData *cal)
{
	
	
	
    uint8_t buf[9];
    memset(buf, 0, sizeof(buf));

    buf[0] = CAL_MAGIC_OK;
    memcpy(&buf[1], &cal->slope,    sizeof(float));//一个slope和zero_adc都是四个字节的
    memcpy(&buf[5], &cal->zero_adc, sizeof(float));

    Flash_ErasePage(CAL_FLASH_ADDR);

    uint32_t *w = (uint32_t *)buf;
    Flash_WriteWord(CAL_FLASH_ADDR + 0, w[0]);
    Flash_WriteWord(CAL_FLASH_ADDR + 4, w[1]);
	Flash_WriteWord(CAL_FLASH_ADDR + 8, w[2]);//这部分代码就是先用缓存区 把调用这个函数时传入的cal整个结构体的数据全部传进来，然后先存进缓存区，之后再存到flash
	//其中需要注意的点就是说 内存的大小
}

/* ---- 两点校准 ----
   原理: pH = (ADC - zero_adc) / slope

   已知: p1 = (pH1, ADC1), p2 = (pH2, ADC2)
   解:
     slope      = (ADC2 - ADC1) / (pH2 - pH1)
     zero_adc   = ADC1 - slope * pH1
*/

CalData Cal_TwoPoint(const CalPoint *p1, const CalPoint *p2)
{
    CalData cal;
    memset(&cal, 0, sizeof(cal));

    float dpH = p2->ref_ph - p1->ref_ph;//这个是两个待测液的差值
    if (dpH == 0.0f) {
        cal.magic_ok = 0;
        return cal;
    }

    cal.slope    = (float)(p2->adc_raw - p1->adc_raw) / dpH;
    cal.zero_adc = (float)p1->adc_raw - cal.slope * p1->ref_ph;
    cal.magic_ok = CAL_MAGIC_OK;

    return cal;
}

/* ---- 应用校准 ---- */

float Cal_Apply(int32_t adc_raw, const CalData *cal)
{
    if (cal->magic_ok != CAL_MAGIC_OK) {
        return 0.0f;
    }

    return ((float)adc_raw - cal->zero_adc) / cal->slope;
}
