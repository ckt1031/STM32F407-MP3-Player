/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.h
 * @brief          : Header for main.c file.
 *                   This file contains the common defines of the application.
 ******************************************************************************
 * @attention
 *
 * Copyright (c) 2026 STMicroelectronics.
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
#include "stm32f4xx_hal.h"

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
#define BTN_PREV_Pin GPIO_PIN_2
#define BTN_PREV_GPIO_Port GPIOE
#define BTN_PREV_EXTI_IRQn EXTI2_IRQn
#define BTN_NEXT_Pin GPIO_PIN_3
#define BTN_NEXT_GPIO_Port GPIOE
#define BTN_NEXT_EXTI_IRQn EXTI3_IRQn
#define TOUCH_IRQ_Pin GPIO_PIN_6
#define TOUCH_IRQ_GPIO_Port GPIOE
#define TOUCH_IRQ_EXTI_IRQn EXTI9_5_IRQn
#define LCD_CS_Pin GPIO_PIN_0
#define LCD_CS_GPIO_Port GPIOB
#define LCD_DCX_Pin GPIO_PIN_1
#define LCD_DCX_GPIO_Port GPIOB
#define LCD_RESET_Pin GPIO_PIN_10
#define LCD_RESET_GPIO_Port GPIOB
#define AMP_SD_MODE_Pin GPIO_PIN_12
#define AMP_SD_MODE_GPIO_Port GPIOD
#define TOUCH_CS_Pin GPIO_PIN_15
#define TOUCH_CS_GPIO_Port GPIOA
#define BTN_PLAY_Pin GPIO_PIN_0
#define BTN_PLAY_GPIO_Port GPIOE
#define BTN_PLAY_EXTI_IRQn EXTI0_IRQn
#define BTN_SPEED_Pin GPIO_PIN_1
#define BTN_SPEED_GPIO_Port GPIOE
#define BTN_SPEED_EXTI_IRQn EXTI1_IRQn

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
