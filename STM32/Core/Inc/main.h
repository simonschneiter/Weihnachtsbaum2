/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f0xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define SW1_Pin GPIO_PIN_8
#define SW1_GPIO_Port GPIOB
#define ARM5_A_Pin GPIO_PIN_0
#define ARM5_A_GPIO_Port GPIOF
#define ARM5_B_Pin GPIO_PIN_1
#define ARM5_B_GPIO_Port GPIOF
#define ARM1_A_Pin GPIO_PIN_0
#define ARM1_A_GPIO_Port GPIOA
#define ARM1_B_Pin GPIO_PIN_1
#define ARM1_B_GPIO_Port GPIOA
#define ARM2_A_Pin GPIO_PIN_2
#define ARM2_A_GPIO_Port GPIOA
#define ARM2_B_Pin GPIO_PIN_3
#define ARM2_B_GPIO_Port GPIOA
#define ARM3_A_Pin GPIO_PIN_4
#define ARM3_A_GPIO_Port GPIOA
#define ARM3_B_Pin GPIO_PIN_5
#define ARM3_B_GPIO_Port GPIOA
#define ARM4_A_Pin GPIO_PIN_6
#define ARM4_A_GPIO_Port GPIOA
#define ARM4_B_Pin GPIO_PIN_7
#define ARM4_B_GPIO_Port GPIOA
#define TOUCH_Pin GPIO_PIN_1
#define TOUCH_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
