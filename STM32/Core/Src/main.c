/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdlib.h>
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
PCD_HandleTypeDef hpcd_USB_FS;

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USB_PCD_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */


// select which led branch/arm {0..4] and set the direction of current through the bidir LED [0,1]
int led_arm(int idx, int dir){

	if (idx==0 && dir==0){
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
	}else if (idx==0 && dir==1){
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
	}else if(idx==1 && dir==0){
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, GPIO_PIN_SET);
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, GPIO_PIN_RESET);
	}else if (idx==1 && dir==1){
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, GPIO_PIN_RESET);
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, GPIO_PIN_SET);
	}else if (idx==2 && dir==0){
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);
	}else if (idx==2 && dir==1){
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_SET);
	}else if (idx==3 && dir==0){
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_6, GPIO_PIN_SET);
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_7, GPIO_PIN_RESET);
	}else if (idx==3 && dir==1){
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_6, GPIO_PIN_RESET);
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_7, GPIO_PIN_SET);
	}else if (idx==4 && dir==0){
		HAL_GPIO_WritePin(GPIOF, GPIO_PIN_0, GPIO_PIN_SET);
		HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_RESET);
	}else if (idx==4 && dir==1){
		HAL_GPIO_WritePin(GPIOF, GPIO_PIN_0, GPIO_PIN_RESET);
		HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_SET);
	}
	return 0;
}



int counter;
int mode;




// Max. count per touch sample. A connected pad gives ~13 (untouched) / ~74 (touched);
// a missing pad never discharges and always hits this limit. 1000 counts take ~0.25 ms,
// so even then interrupts are off only very briefly.
#define TOUCH_TIMEOUT    1000

static uint32_t touch_sample(void)
{
    uint32_t count = 0;

    GPIOB->PUPDR &= ~(3U << 2);                              // PB1: no pull-up/down
    GPIOB->BSRR   = GPIO_PIN_1;                              // output level high
    GPIOB->MODER  = (GPIOB->MODER & ~(3U << 2)) | (1U << 2); // PB1 = output -> charge pad
    for (volatile int i = 0; i < 20; i++);                   // let it charge

    __disable_irq();                                         // keep SysTick from disturbing the count
    GPIOB->MODER &= ~(3U << 2);                              // PB1 = input -> discharge via 1M
    while ((GPIOB->IDR & GPIO_PIN_1) && count < TOUCH_TIMEOUT) // count until pin reads low
        count++;
    __enable_irq();

    return count;
}

static uint32_t touch_read(void)                             // average of 16 samples
{
    uint32_t sum = 0;
    for (int i = 0; i < 16; i++)
        sum += touch_sample();
    return sum / 16;
}

static uint32_t touch_baseline;
static uint8_t  touch_enabled = 0;   // 0 = no touch pad detected at startup -> touch ignored

// --- non-blocking state (HAL_GetTick based) ---
static uint32_t fade_tick = 0;   // mode 0: time of the last fade update
static uint8_t  btn_raw   = 0;   // SW1 last raw reading
static uint8_t  btn_state = 0;   // SW1 debounced state
static uint32_t btn_tick  = 0;   // time of last SW1 change
static uint16_t seq_step  = 0;   // mode 1/2: current pattern
static uint32_t seq_tick  = 0;   // mode 1/2: time the current pattern started
static uint8_t  speed_idx = 0;   // touch button: 0 = normal, 1 = slow, 2 = fast

// Speed settings, selected by the touch button (normal -> slow -> fast -> normal ...)
//                                        normal  slow  fast
static const uint8_t  speed_fade[3]    = {    2,    6,    1 };  // mode 0: fade slow-down factor
static const uint16_t speed_step_ms[3] = { 1000, 2000,  333 };  // mode 1/2: time per step [ms]

// Mode 0: every arm has its own fade period in ms (one full fade there and back).
// The periods are prime numbers around the old 1.2-1.4 s, so they share no common
// factor: the combined pattern of all 5 arms only repeats after their product,
// about 3.8e15 ms (~120'000 years).
#define ARMS 5
static const uint16_t fade_period[ARMS] = { 1201, 1259, 1301, 1361, 1423 };
static uint32_t fade_pos[ARMS];  // current position in each period, 0 .. period*slowdown-1 [ms]

// Slow-down factor for all arms: 1 = periods above, 2 = twice as slow, 3 = three times, ...
// It is a variable, so it can also be changed at run time (e.g. in the debugger). Must be >= 1.
static uint32_t fade_slowdown = 2;   // set by the touch button: 2 (normal), 6 (slow), 1 (fast)

static void fade_reset(void)
{
	// start the arms evenly spread over their cycle (0, 1/5, 2/5, ...)
	for (int i = 0; i < ARMS; i++) {
		fade_pos[i] = fade_period[i] * fade_slowdown * i / ARMS;
	}
}

// Change the slow-down factor while keeping every arm at the same point of its fade,
// so the LEDs don't jump.
static void fade_set_slowdown(uint32_t new_slowdown)
{
	for (int i = 0; i < ARMS; i++) {
		fade_pos[i] = fade_pos[i] * new_slowdown / fade_slowdown;
	}
	fade_slowdown = new_slowdown;
}

// --- touch button (PB1) ---
#define TOUCH_READ_MS    40   // read the touch pad every 40 ms (a reading takes ~0.1-0.3 ms)
#define TOUCH_ON_MARGIN  30   // counts above baseline -> touched   (measured: ~13 untouched, ~74 touched)
#define TOUCH_OFF_MARGIN 15   // counts above baseline -> released  (hysteresis against flicker)
static uint8_t  touch_state = 0; // 1 = finger on the pad
static uint32_t touch_tick  = 0; // time of the last touch reading

// Called from the main loop; returns 1 once per new touch (finger put on the pad).
static uint8_t touch_pressed(uint32_t now)
{
	if ((now - touch_tick) < TOUCH_READ_MS) {
		return 0;
	}
	touch_tick = now;

	uint32_t t = touch_read();
	if (t >= TOUCH_TIMEOUT / 2) {
		return 0;                                       // invalid reading (pad not discharging)
	}
	if (!touch_state) {
		if (t > touch_baseline + TOUCH_ON_MARGIN) {
			touch_state = 1;
			return 1;                                   // new touch
		}
		touch_baseline = (touch_baseline * 15 + t) / 16; // follow slow drift while untouched
	} else if (t < touch_baseline + TOUCH_OFF_MARGIN) {
		touch_state = 0;                                // finger removed
	}
	return 0;
}

// Mode 1 and 2 patterns. Bit n = output level of PAn (PA0..PA7) resp. PFn (PF0..PF1).
// Per arm: A high = direction 0, B high = direction 1, both low = off.
//
// Mode 1: 32 steps = every combination of the 5 arms (direction 0/1) exactly once.
//   Exactly one arm switches per step (Gray code), never the same arm twice in a row.
static const uint8_t seq32_pa[] = {
	0x55, 0x65, 0x66, 0x6A, 0x5A, 0x5A, 0x56, 0x66, 0xA6, 0xA6, 0xAA, 0xA9, 0x69, 0x59, 0x59, 0x99,
	0xA9, 0xA5, 0xA5, 0x95, 0x99, 0x9A, 0x9A, 0xAA, 0x6A, 0x69, 0x65, 0x55, 0x95, 0x96, 0x96, 0x56
};
static const uint8_t seq32_pf[] = {
	1, 1, 1, 1, 1, 2, 2, 2, 2, 1, 1, 1, 1, 1, 2, 2,
	2, 2, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1
};

// Mode 2: 192 steps = every combination of the 5 arms (direction 0 / direction 1 / off)
//   with at least 3 arms on (at most 2 off), each exactly once. Exactly one arm changes
//   per step, never the same arm twice in a row, and the arms change in an irregular order.
static const uint8_t seq192_pa[] = {
	0x55, 0x56, 0x16, 0x06, 0x05, 0x05, 0x09, 0x0A, 0x0A, 0x1A, 0x12, 0x11, 0x21, 0x21, 0x22, 0x12,
	0x1A, 0x1A, 0x19, 0x29, 0x25, 0x26, 0x16, 0x16, 0x14, 0x18, 0x18, 0x28, 0x24, 0x24, 0x26, 0x06,
	0x86, 0x82, 0x81, 0x81, 0x41, 0x42, 0x42, 0x46, 0x44, 0x84, 0x84, 0x88, 0x48, 0x48, 0x4A, 0x8A,
	0x8A, 0x86, 0x46, 0x46, 0x44, 0x54, 0x14, 0x15, 0x15, 0x55, 0x54, 0x64, 0x64, 0x60, 0x50, 0x52,
	0x52, 0x56, 0x66, 0x65, 0x61, 0x51, 0x51, 0x91, 0x90, 0xA0, 0xA4, 0xA4, 0x94, 0x98, 0x58, 0x68,
	0x68, 0xA8, 0x98, 0x94, 0x95, 0x95, 0x91, 0xA1, 0xA1, 0x61, 0x65, 0x45, 0x45, 0x85, 0xA5, 0xA5,
	0x25, 0x26, 0x22, 0x62, 0x62, 0x6A, 0x2A, 0x2A, 0x29, 0x09, 0x49, 0x4A, 0x4A, 0x5A, 0x59, 0x99,
	0x89, 0x89, 0x85, 0x86, 0x96, 0x96, 0x9A, 0xAA, 0xA8, 0xA8, 0x88, 0x89, 0x85, 0x45, 0x55, 0x54,
	0x50, 0x60, 0xA0, 0xA4, 0x94, 0x96, 0x56, 0x52, 0x62, 0x61, 0xA1, 0xA5, 0x95, 0x15, 0x11, 0x51,
	0x41, 0x49, 0x49, 0x69, 0xA9, 0xA9, 0x99, 0x19, 0x19, 0x29, 0x25, 0x65, 0x64, 0x68, 0x28, 0x2A,
	0x6A, 0x66, 0x66, 0xA6, 0xA2, 0x82, 0x8A, 0xAA, 0x6A, 0x69, 0x69, 0xA9, 0xAA, 0x9A, 0x92, 0xA2,
	0xA6, 0xA6, 0xA2, 0x92, 0x92, 0x9A, 0x5A, 0x5A, 0x59, 0x99, 0x91, 0x90, 0x98, 0x58, 0x58, 0x59
};
static const uint8_t seq192_pf[] = {
	1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1, 2, 2, 2,
	2, 0, 0, 0, 0, 0, 0, 2, 2, 2, 1, 1, 1, 2, 2, 2,
	2, 2, 2, 1, 1, 1, 2, 2, 2, 2, 1, 1, 1, 2, 2, 2,
	0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1,
	0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0,
	1, 1, 1, 1, 1, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 1,
	1, 1, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0,
	0, 1, 1, 1, 1, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2, 2,
	2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
	2, 2, 0, 0, 0, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2,
	2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2,
	2, 0, 0, 0, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 1, 1
};

typedef struct {
	const uint8_t *pa;
	const uint8_t *pf;
	uint16_t       steps;
} seq_t;

static const seq_t seqs[2] = {
	{ seq32_pa,  seq32_pf,  sizeof(seq32_pa)  },   // mode 1
	{ seq192_pa, seq192_pf, sizeof(seq192_pa) },   // mode 2
};

static uint32_t seq_step_ms = 1000;   // time per step, set by the touch button: 1000 / 2000 / 333 ms

static void seq_apply(const seq_t *s, uint16_t step)
{
	// set the '1' bits, reset the '0' bits, in one write per port
	GPIOA->BSRR = s->pa[step] | ((uint32_t)(~s->pa[step] & 0xFFu) << 16);
	GPIOF->BSRR = s->pf[step] | ((uint32_t)(~s->pf[step] & 0x03u) << 16);
}



/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* USER CODE BEGIN 1 */
	GPIOB->PUPDR = (GPIOB->PUPDR & ~(3U << 2)) | (2U << 2);   // TEST: internal pull-down (~40k)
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
  MX_USB_PCD_Init();
  /* USER CODE BEGIN 2 */


  counter = 0;

  fade_reset();
  mode = 0;


  touch_baseline = touch_read();       // don't touch the pad during startup
  // board variant without touch pad: the pin never discharges -> reading near the timeout
  touch_enabled = (touch_baseline < TOUCH_TIMEOUT / 2);

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {

	  uint32_t now = HAL_GetTick();

	  // --- SW1 (PB8): next mode on press only (0 -> 1 -> 2 -> 0), 50 ms debounce ---
	  uint8_t btn = (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_8) == GPIO_PIN_SET);
	  if (btn != btn_raw) {                  // input changed -> restart debounce time
		  btn_raw  = btn;
		  btn_tick = now;
	  }
	  if ((now - btn_tick) >= 50 && btn_raw != btn_state) {   // stable for 50 ms
		  btn_state = btn_raw;
		  if (btn_state) {                   // pressed (not released)
			  mode = (mode + 1) % 3;   // 0 = fade, 1 = 32-step sequence, 2 = 192-step sequence
			  if (mode == 0) {
				  fade_reset();
				  fade_tick = now;
			  } else {
				  seq_step = 0;
				  seq_apply(&seqs[mode - 1], seq_step);
				  seq_tick = now;
			  }
		  }
	  }


	  // --- touch button: next speed (normal -> slow -> fast -> normal ...) ---
	  //     mode 0:   fade slow-down 2 / 6 / 1  (fast = twice as fast as normal)
	  //     mode 1/2: 1000 / 2000 / 333 ms per step  (fast = 3x as fast as normal)
	  if (touch_enabled && touch_pressed(now)) {
		  speed_idx = (speed_idx + 1) % 3;
		  fade_set_slowdown(speed_fade[speed_idx]);
		  seq_step_ms = speed_step_ms[speed_idx];
	  }


	  if (mode == 0) {

		  // software PWM with 20 steps (counter 0..19): runs as fast as the loop,
		  // it never waits, so the LEDs don't flicker
		  counter++;
		  if (counter > 19) {
			  counter = 0;
		  }

		  // fade: time based via HAL_GetTick(), independent of the loop speed
		  uint32_t elapsed = now - fade_tick;
		  fade_tick = now;

		  for (int i = 0; i < ARMS; i++) {
			  uint32_t period = fade_period[i] * fade_slowdown;   // effective period [ms]
			  fade_pos[i] = (fade_pos[i] + elapsed) % period;

			  // triangle fade: x runs 0..39 over the period -> abs(x - 20) runs 20..0..19,
			  // so the arm fades smoothly to the other direction and back (20 PWM steps)
			  int x = (int)(fade_pos[i] * 40 / period);
			  led_arm(i, counter > abs(x - 20));
		  }

	  } else {

		  // mode 1/2: next pattern every seq_step_ms, without blocking
		  const seq_t *s = &seqs[mode - 1];
		  if ((now - seq_tick) >= seq_step_ms) {
			  seq_tick = now;
			  seq_step = (seq_step + 1) % s->steps;
			  seq_apply(s, seq_step);
		  }
	  }


    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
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
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI|RCC_OSCILLATORTYPE_HSI48;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSI48State = RCC_HSI48_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL5;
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
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_USB;
  PeriphClkInit.UsbClockSelection = RCC_USBCLKSOURCE_HSI48;

  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief USB Initialization Function
  * @param None
  * @retval None
  */
static void MX_USB_PCD_Init(void)
{

  /* USER CODE BEGIN USB_Init 0 */

  /* USER CODE END USB_Init 0 */

  /* USER CODE BEGIN USB_Init 1 */

  /* USER CODE END USB_Init 1 */
  hpcd_USB_FS.Instance = USB;
  hpcd_USB_FS.Init.dev_endpoints = 8;
  hpcd_USB_FS.Init.speed = PCD_SPEED_FULL;
  hpcd_USB_FS.Init.phy_itface = PCD_PHY_EMBEDDED;
  hpcd_USB_FS.Init.low_power_enable = DISABLE;
  hpcd_USB_FS.Init.lpm_enable = DISABLE;
  hpcd_USB_FS.Init.battery_charging_enable = DISABLE;
  if (HAL_PCD_Init(&hpcd_USB_FS) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USB_Init 2 */

  /* USER CODE END USB_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
/* USER CODE BEGIN MX_GPIO_Init_1 */
/* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOF, ARM5_A_Pin|ARM5_B_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, ARM1_A_Pin|ARM1_B_Pin|ARM2_A_Pin|ARM2_B_Pin
                          |ARM3_A_Pin|ARM3_B_Pin|ARM4_A_Pin|ARM4_B_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(TOUCH_GPIO_Port, TOUCH_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : SW1_Pin */
  GPIO_InitStruct.Pin = SW1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(SW1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : ARM5_A_Pin ARM5_B_Pin */
  GPIO_InitStruct.Pin = ARM5_A_Pin|ARM5_B_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);

  /*Configure GPIO pins : ARM1_A_Pin ARM1_B_Pin ARM2_A_Pin ARM2_B_Pin
                           ARM3_A_Pin ARM3_B_Pin ARM4_A_Pin ARM4_B_Pin */
  GPIO_InitStruct.Pin = ARM1_A_Pin|ARM1_B_Pin|ARM2_A_Pin|ARM2_B_Pin
                          |ARM3_A_Pin|ARM3_B_Pin|ARM4_A_Pin|ARM4_B_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : TOUCH_Pin */
  GPIO_InitStruct.Pin = TOUCH_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(TOUCH_GPIO_Port, &GPIO_InitStruct);

/* USER CODE BEGIN MX_GPIO_Init_2 */
/* USER CODE END MX_GPIO_Init_2 */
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
