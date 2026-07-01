/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * <h2><center>&copy; Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.</center></h2>
  *
  * This software component is licensed by ST under BSD 3-Clause license,
  * the "License"; You may not use this file except in compliance with the
  * License. You may obtain a copy of the License at:
  *                        opensource.org/licenses/BSD-3-Clause
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "spi.h"
#include "usart.h"
#include "gpio.h"
#include <stdio.h>


/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "tm7707.h"
#include "temperature.h"
#include "temp_calibration.h"
#include "ph.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
char    uart_buf[80];
float   r_pt100;
float   temperature;
float   ph_value;
float   ph_voltage;   /* CH1 raw voltage for pH calibration */
float   v_r2_raw;     /* CH2 raw voltage for temperature calibration */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */

int main(void)
{
  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_SPI1_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  TM7707_Init(TM7707_FILTER_50HZ);

  /* 加载温度校准数据 (从Flash), 未校准则使用默认参数 */
  TempCal_Init();

  /* 加载pH校准数据 (从Flash), 未校准则使用默认参数 */
  Ph_Init();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */

  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */

    /* 等待 TM7707 数据就绪 (DRDY 拉低) — CH2 (温度) */
    if (TM7707_DRDY_READ() == GPIO_PIN_RESET) {
        HAL_Delay(1);
        if (TM7707_DRDY_READ() == GPIO_PIN_RESET) {

            /* ================================================
             *  1. 读取 CH2 — 温度
             * ================================================ */
            {
                int32_t  adc_raw  = TM7707_ReadData(TM7707_CH2);
                uint32_t raw24    = (uint32_t)adc_raw & 0x00FFFFFF;
                v_r2_raw = g_temp_cal.v_supply_eff * ((float)raw24 / 8388608.0f - 1.0f);
                if (v_r2_raw < 0.0f) v_r2_raw = -v_r2_raw;

                /* 计算PT100阻值 (应用温度校准) */
                r_pt100 = TempCal_ApplyResistance(v_r2_raw, &g_temp_cal);

                /* 等待 DRDY 恢复高电平 */
                while (TM7707_DRDY_READ() == GPIO_PIN_RESET);

                /* 电阻 → 温度 */
                temperature = PT100_ResistanceToTemperature(r_pt100);
            }

            /* ================================================
             *  2. 读取 CH1 — pH (封装: 通道切换+ADC读取+校准)
             * ================================================ */
            ph_value = Ph_ReadAndConvert(temperature, &ph_voltage);

            /* ================================================
             *  3. 串口输出温度 + pH
             * ================================================ */
            {
                int len = sprintf(uart_buf,
                        "T=%.2f C  R=%.1f ohm  pH=%.2f\r\n",
                        temperature, r_pt100, ph_value);
                HAL_UART_Transmit(&huart1, (uint8_t *)uart_buf, len, 100);
            }

            /* ================================================
             *  4. 检测串口校准指令 (非阻塞, 1ms超时)
             *     温度: '1' '2' 's' 'o'
             *     pH:   'a' 'b' 'c' 'p' 'q'
             * ================================================ */
            {
                uint8_t rx_char;
                if (HAL_UART_Receive(&huart1, &rx_char, 1, 1) == HAL_OK) {
                    /* 温度校准指令 */
                    if (rx_char == '1' || rx_char == '2'
                        || rx_char == 's' || rx_char == 'o') {
                        TempCal_ProcessUartChar(rx_char, v_r2_raw,
                                                r_pt100, temperature);
                    }
                    /* pH 校准指令 */
                    else if (rx_char == 'a' || rx_char == 'b'
                          || rx_char == 'c' || rx_char == 'p'
                          || rx_char == 'q') {
                        Ph_ProcessUartChar(rx_char, ph_voltage,
                                           ph_value, temperature);
                    }
                }
            }
        }
    }
  /* USER CODE END 3 */
}


/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL4;
  RCC_OscInitStruct.PLL.PREDIV = RCC_PREDIV_DIV1;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_USART1;
  PeriphClkInit.Usart1ClockSelection = RCC_USART1CLKSOURCE_PCLK1;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
