/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define TMP117_ADDR 0x48
#define TMP117_REG_DEVICE_ID 0x0F // register address
#define TMP117_DEVICE_ID 0x0117 // contents we expect from register
#define TMP117_REG_TEMP_RESULT 0x00
#define TMP117_PROBE_ADDR   0x49

#define SHT45_ADDR 0x44
#define SHT45_CMD_READ_SERIAL 0x89
#define SHT45_CMD_MEASURE_HIGH 0xFD
#define SHT_CRC_POLY    0x31
#define SHT_CRC_INIT    0xFF

#define STC31_ADDR 0x29
#define STC31_CMD_SET_MODE 0x3615
#define STC31_CMD_SET_RH 0x3624
#define STC31_CMD_SET_TEMP 0x361E
#define STC31_CMD_SET_PRESS 0x362F
#define STC31_CMD_MEASURE 0x3639
#define STC31_MODE 0x0011
#define STC31_PRESSURE_MBAR 1013

#define SELFTEST    1       /* set to 0 for the board firmware */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

RTC_HandleTypeDef hrtc;

UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */

volatile uint8_t wake_flag = 0;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_RTC_Init(void);
/* USER CODE BEGIN PFP */

static void uart_puts(const char *s);

static HAL_StatusTypeDef tmp117_read_mdeg(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *mdeg);
static uint8_t sht_crc8(const uint8_t *data, uint8_t len);
static void print_temp(const char *label, HAL_StatusTypeDef st, int32_t mdeg);

static HAL_StatusTypeDef stc31_read_product_id(I2C_HandleTypeDef *hi2c, uint8_t addr, uint32_t *product, uint8_t serial[8]);
static int32_t stc31_raw_to_ppm(uint16_t raw);
static uint16_t stc31_rh_to_input(int32_t rh_milli_pct);
static int16_t stc31_temp_to_input(int32_t t_milli_c);
static void check_i32(const char *label, int32_t got, int32_t expect);
static void stc31_selftest(void);
static HAL_StatusTypeDef stc31_write_arg(I2C_HandleTypeDef *hi2c, uint8_t addr, uint16_t cmd, uint16_t arg);
static HAL_StatusTypeDef stc31_measure_ppm(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t rh_milli, int32_t temp_milli, int32_t *ppm);


static HAL_StatusTypeDef sht45_read_rh(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *rh_milli);
static int32_t sht45_raw_to_mrh(uint16_t raw);
static void print_rh(const char *label, HAL_StatusTypeDef st, int32_t rh_milli);
static void sht45_selftest(void);


#if SELFTEST
static void crc_selftest(void);
#endif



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
  MX_I2C1_Init();
  MX_USART2_UART_Init();
  MX_RTC_Init();
  /* USER CODE BEGIN 2 */


  char buf[64];

  uart_puts("boot\r\n");
  uart_puts("I2C scan\r\n");

  // I2C scan, loop through all the addresses
  for (uint8_t addr = 1; addr < 127; addr++){

	  // check if device is ready (has the current address), shift the address byte left by 1, store the status.
	  HAL_StatusTypeDef I2C_status = HAL_I2C_IsDeviceReady(&hi2c1, addr<<1, 1, 10);
	  if (I2C_status == HAL_OK){
		  snprintf(buf, sizeof(buf), "found 0x%02X\r\n", (unsigned int)addr); // format string
		  uart_puts(buf); //send the contents of buf
	  }
  }
  uart_puts("scan done\r\n");

  //read product id of stc31-c
  uint32_t prod = 0;
  uint8_t ser[8];
  HAL_StatusTypeDef st_stc31 = stc31_read_product_id(&hi2c1, STC31_ADDR, &prod, ser);

  if (st_stc31 == HAL_OK && (prod >> 8) == 0x080103) {
      snprintf(buf, sizeof(buf), "STC31 ID PASS: %08lX (rev %02lX)\r\n", (unsigned long)prod, (unsigned long)(prod & 0xFF));
  } else {
      snprintf(buf, sizeof(buf), "STC31 ID FAIL: status=%d err=0x%lX prod=%08lX\r\n", (int)st_stc31, (unsigned long)HAL_I2C_GetError(&hi2c1), (unsigned long)prod);
  }
  uart_puts(buf);

  // set the gas mode of the stc31
  st_stc31 = stc31_write_arg(&hi2c1, STC31_ADDR, STC31_CMD_SET_MODE, STC31_MODE);
  snprintf(buf, sizeof(buf), (st_stc31 == HAL_OK) ? "STC31 mode set OK\r\n" : "STC31 mode set FAIL, err=0x%lX\r\n", (unsigned long)HAL_I2C_GetError(&hi2c1));
  uart_puts(buf);

  // tmp117 check
  uint8_t data[2];

  HAL_StatusTypeDef status = HAL_I2C_Mem_Read(&hi2c1, TMP117_ADDR <<1, TMP117_REG_DEVICE_ID, I2C_MEMADD_SIZE_8BIT, data, 2, 100); //this I2C bus, this chip (shifted), this register, the register address is one byte long, put the result in data, read 2 bytes, wait at most 100 ms.
  if (status != HAL_OK){
	  snprintf(buf, sizeof(buf), "TMP117 read fail, status=%d, err=0x%1X\r\n", (int)status, (unsigned long)HAL_I2C_GetError(&hi2c1) );
	  uart_puts(buf);
  } else {
	  uint16_t fullData = (data[0] << 8) | data[1];
	  snprintf(buf, sizeof(buf), "ID = 0x%04X\r\n", (unsigned int)fullData);
	  uart_puts(buf);

	  if (fullData == TMP117_DEVICE_ID){
		  uart_puts("TMP117 OK\r\n");
	  } else{
		  uart_puts("Wrong device\r\n");
	  }
  }


  uint8_t cmd = SHT45_CMD_READ_SERIAL;
  uint8_t rx[6];

  HAL_StatusTypeDef st = HAL_I2C_Master_Transmit(&hi2c1, SHT45_ADDR << 1, &cmd, 1, 100);
  if (st != HAL_OK){
	  snprintf(buf, sizeof(buf), "SHT45 cmd fail, status=%d, err=0x%lX\r\n", (int)st, (unsigned long)HAL_I2C_GetError(&hi2c1));
  } else {
	HAL_Delay(10);

	st = HAL_I2C_Master_Receive(&hi2c1, SHT45_ADDR << 1, rx, 6, 100);
	if (st == HAL_OK){
		  snprintf(buf, sizeof(buf), "SHT45 raw: %02X %02X %02X %02X %02X %02X\r\n",
				 (unsigned int)rx[0], (unsigned int)rx[1], (unsigned int)rx[2],
				 (unsigned int)rx[3], (unsigned int)rx[4], (unsigned int)rx[5]);
	  } else {
		  snprintf(buf, sizeof(buf), "SHT45 read fail, status=%d, err=0x%lX\r\n", (int)st, (unsigned long)HAL_I2C_GetError(&hi2c1));
	  }
  }
  uart_puts(buf);

#if SELFTEST
  crc_selftest();
  sht45_selftest();
  stc31_selftest();
#endif


  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */

	  // checks if the interrupt has been fired and the wake_flag is set to 1
	  if (wake_flag){
		  wake_flag = 0;
		  uart_puts("wake\r\n");

		  // read and print the temperature from main TMP117 sensor and probe
		  int32_t temp_main = 0;
		  HAL_StatusTypeDef st_main = tmp117_read_mdeg(&hi2c1, TMP117_ADDR, &temp_main);
		  print_temp("main ", st_main, temp_main);

		  int32_t temp_probe = 0;
		  HAL_StatusTypeDef st_probe = tmp117_read_mdeg(&hi2c1, TMP117_PROBE_ADDR, &temp_probe);
		  print_temp("probe ", st_probe, temp_probe);

		  // read and print the relative humidity from the SHT45
		  int32_t rh = 0;
		  HAL_StatusTypeDef st_rh = sht45_read_rh(&hi2c1, SHT45_ADDR, &rh);
		  print_rh("sht45", st_rh, rh);

		  // read and print the CO2 measurement from STC31
		  int32_t ppm = 0;
		  if (st_main == HAL_OK && st_rh == HAL_OK) {
		      HAL_StatusTypeDef st_co2 = stc31_measure_ppm(&hi2c1, STC31_ADDR, rh, temp_main, &ppm);
		      if (st_co2 == HAL_OK)
		          snprintf(buf, sizeof(buf), "stc31  CO2 = %ld ppm\r\n", (long)ppm);
		      else
		          snprintf(buf, sizeof(buf), "stc31  read fail, status=%d, err=0x%lX\r\n",
		                   (int)st_co2, (unsigned long)HAL_I2C_GetError(&hi2c1));
		  } else {
		      snprintf(buf, sizeof(buf), "stc31  skipped, no valid T/RH\r\n");
		  }
		  uart_puts(buf);

		  HAL_GPIO_TogglePin(LD2_GPIO_Port, LD2_Pin);

	  }

	  uart_puts("sleep\r\n");

	  __disable_irq();
	  if (!wake_flag) {
		  // Make sure mcu goes into Stop 2 mode which stops all clocks other than RTC
		  HAL_SuspendTick(); // stops SysTick from firing every ms to drive HAL_Delay
		  HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);
		  HAL_ResumeTick();
	  }
	  __enable_irq();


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

  /** Configure the main internal regulator output voltage
  */
  if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure LSE Drive Capability
  */
  HAL_PWR_EnableBkUpAccess();
  __HAL_RCC_LSEDRIVE_CONFIG(RCC_LSEDRIVE_LOW);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSE|RCC_OSCILLATORTYPE_MSI;
  RCC_OscInitStruct.LSEState = RCC_LSE_ON;
  RCC_OscInitStruct.MSIState = RCC_MSI_ON;
  RCC_OscInitStruct.MSICalibrationValue = 0;
  RCC_OscInitStruct.MSIClockRange = RCC_MSIRANGE_6;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_MSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }

  /** Enable MSI Auto calibration
  */
  HAL_RCCEx_EnableMSIPLLMode();
}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.Timing = 0x00100D14;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Analogue filter
  */
  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Digital filter
  */
  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief RTC Initialization Function
  * @param None
  * @retval None
  */
static void MX_RTC_Init(void)
{

  /* USER CODE BEGIN RTC_Init 0 */

  /* USER CODE END RTC_Init 0 */

  /* USER CODE BEGIN RTC_Init 1 */

  /* USER CODE END RTC_Init 1 */

  /** Initialize RTC Only
  */
  hrtc.Instance = RTC;
  hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
  hrtc.Init.AsynchPrediv = 127;
  hrtc.Init.SynchPrediv = 255;
  hrtc.Init.OutPut = RTC_OUTPUT_DISABLE;
  hrtc.Init.OutPutRemap = RTC_OUTPUT_REMAP_NONE;
  hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
  hrtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
  if (HAL_RTC_Init(&hrtc) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN RTC_Init 2 */

  if (HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, 4, RTC_WAKEUPCLOCK_CK_SPRE_16BITS) != HAL_OK)
  {
      Error_Handler();
  }

  /* USER CODE END RTC_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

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
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

static void uart_puts(const char *s){

	int n = strlen(s);
	HAL_StatusTypeDef st = HAL_UART_Transmit(&huart2, (uint8_t *)s, n, 100);
	if (st != HAL_OK) { Error_Handler(); }

}

static HAL_StatusTypeDef tmp117_read_mdeg(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *mdeg){

	uint8_t data[2];

	HAL_StatusTypeDef status = HAL_I2C_Mem_Read(&hi2c1, addr <<1, TMP117_REG_TEMP_RESULT, I2C_MEMADD_SIZE_8BIT, data, 2, 100 );

	if (status == HAL_OK){
		int16_t raw = (data[0] << 8) | data[1];
		*mdeg = (int32_t)raw * 125 / 16;
	}
	return status;

}

static void print_temp(const char *label, HAL_StatusTypeDef st, int32_t mdeg){

	char line[64];

	if (st == HAL_OK){
	  const char *sign = "";
	  if (mdeg < 0){
		  sign = "-";
		  mdeg = -mdeg;
	  }
	  snprintf(line, sizeof(line), "%s  T = %s%ld.%03ld C\r\n", label, sign, (long)(mdeg / 1000), (long)(mdeg % 1000));
	} else {
	  snprintf(line, sizeof(line), "%s  read fail, status=%d, err=0x%lX\r\n", label, (int)st, (unsigned long)HAL_I2C_GetError(&hi2c1));
	}
	uart_puts(line);

}

static HAL_StatusTypeDef sht45_read_rh(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *rh_milli){

	uint8_t cmd = SHT45_CMD_MEASURE_HIGH;
	uint8_t rx[6];

	HAL_StatusTypeDef st = HAL_I2C_Master_Transmit(hi2c, addr << 1, &cmd, 1, 100);
	if (st != HAL_OK) return st;

	HAL_Delay(10);

	st = HAL_I2C_Master_Receive(hi2c, addr << 1, rx, 6, 100);
	if (st != HAL_OK) return st;

	if (sht_crc8(&rx[3], 2) != rx[5]) return HAL_ERROR;   /* humidity word */

	uint16_t rh_raw = ((uint16_t)rx[3] << 8) | rx[4];

	*rh_milli = sht45_raw_to_mrh(rh_raw);

	return HAL_OK;

}

static int32_t sht45_raw_to_mrh(uint16_t raw){

	int32_t mrh = (int32_t)raw * 25000 / 13107 - 6000;

	if (mrh < 0) mrh = 0;
	if (mrh > 100000) mrh = 100000;

	return mrh;

}

static void print_rh(const char *label, HAL_StatusTypeDef st, int32_t rh_milli){

	char buf[64];

	if(st == HAL_OK){
		snprintf(buf, sizeof(buf), "%s  RH = %ld.%03ld %%\r\n", label, (long)(rh_milli / 1000), (long)(rh_milli % 1000));
	} else {
		snprintf(buf, sizeof(buf), "%s  read fail, status=%d, err=0x%lX\r\n", label, (int)st, (unsigned long)HAL_I2C_GetError(&hi2c1));
	}

	uart_puts(buf);

}


static uint8_t sht_crc8(const uint8_t *data, uint8_t len){

	uint8_t crc = SHT_CRC_INIT;
	for (uint8_t i = 0; i < len; i++) {
	        crc ^= data[i];                      /* mix the next byte into the CRC */

	        for (uint8_t bit = 0; bit < 8; bit++) {
	            if (crc & 0x80) {
	                crc = (crc << 1);
	                crc ^= SHT_CRC_POLY;
	            } else {
	                crc = crc << 1;
	            }
	        }
	    }
	    return crc;
}

static int32_t stc31_raw_to_ppm(uint16_t raw){

	return ((int32_t)raw - 16384) * 15625 / 512;

}

static uint16_t stc31_rh_to_input(int32_t rh_milli_pct){

	if (rh_milli_pct < 0) rh_milli_pct = 0;
	if (rh_milli_pct > 100000) rh_milli_pct = 100000;
	return (uint16_t)(rh_milli_pct * 13107 / 20000);

}

static int16_t stc31_temp_to_input(int32_t t_milli_c){

	return (int16_t)(t_milli_c / 5);

}

static HAL_StatusTypeDef stc31_read_product_id(I2C_HandleTypeDef *hi2c, uint8_t addr, uint32_t *product, uint8_t serial[8]){

	uint8_t cmd1[2] = {0x36, 0x7C};
	uint8_t cmd2[2] = {0xE1, 0x02};
	uint8_t rx[18];

	HAL_StatusTypeDef st = HAL_I2C_Master_Transmit(hi2c, addr << 1, cmd1, 2, 100);
	if (st != HAL_OK) return st;
	st = HAL_I2C_Master_Transmit(hi2c, addr << 1, cmd2, 2, 100);
	if (st != HAL_OK) return st;
	st = HAL_I2C_Master_Receive(hi2c, addr << 1, rx, 18, 100);
	if (st != HAL_OK) return st;

	// every word is data, data, CRC (checks all 6)
	for (uint8_t i = 0; i < 18; i += 3) {
		if (sht_crc8(&rx[i], 2) != rx[i + 2]) return HAL_ERROR;
	}

	//product number is words 1-2, skipping the CRC at rx[2]
	*product = ((uint32_t)rx[0] << 24) | ((uint32_t)rx[1] << 16) | ((uint32_t)rx[3] << 8)  |  (uint32_t)rx[4];

	//serial number: words 3-6, skipping the CRCs at rx[8], rx[11], rx[14], rx[17]
	serial[0] = rx[6];
	serial[1] = rx[7];
	serial[2] = rx[9];
	serial[3] = rx[10];
	serial[4] = rx[12];
	serial[5] = rx[13];
	serial[6] = rx[15];
	serial[7] = rx[16];

	return HAL_OK;
}

static HAL_StatusTypeDef stc31_write_arg(I2C_HandleTypeDef *hi2c, uint8_t addr, uint16_t cmd, uint16_t arg)
{
    uint8_t tx[5];
    tx[0] = (uint8_t)(cmd >> 8);
    tx[1] = (uint8_t)(cmd & 0xFF);
    tx[2] = (uint8_t)(arg >> 8);
    tx[3] = (uint8_t)(arg & 0xFF);
    tx[4] = sht_crc8(&tx[2], 2);          /* CRC over the argument only */
    return HAL_I2C_Master_Transmit(hi2c, addr << 1, tx, 5, 100);
}

static HAL_StatusTypeDef stc31_measure_ppm(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t rh_milli, int32_t temp_milli, int32_t *ppm)
{
    HAL_StatusTypeDef st;
    uint8_t cmd[2] = { STC31_CMD_MEASURE >> 8, STC31_CMD_MEASURE & 0xFF };
    uint8_t rx[6];

    st = stc31_write_arg(hi2c, addr, STC31_CMD_SET_RH, stc31_rh_to_input(rh_milli));
    if (st != HAL_OK) return st;
    st = stc31_write_arg(hi2c, addr, STC31_CMD_SET_TEMP,
                         (uint16_t)stc31_temp_to_input(temp_milli));
    if (st != HAL_OK) return st;
    st = stc31_write_arg(hi2c, addr, STC31_CMD_SET_PRESS, STC31_PRESSURE_MBAR);
    if (st != HAL_OK) return st;

    st = HAL_I2C_Master_Transmit(hi2c, addr << 1, cmd, 2, 100);
    if (st != HAL_OK) return st;

    HAL_Delay(120);                        /* max measure time is 110 ms */

    st = HAL_I2C_Master_Receive(hi2c, addr << 1, rx, 6, 100);
    if (st != HAL_OK) return st;

    if (sht_crc8(&rx[0], 2) != rx[2]) return HAL_ERROR;   /* gas word only */

    uint16_t raw = ((uint16_t)rx[0] << 8) | rx[1];
    *ppm = stc31_raw_to_ppm(raw);
    return HAL_OK;
}

#if SELFTEST
static void crc_selftest(void)
{
    char line[64];
    uint8_t r;

    /* 1. datasheet test vector */
    const uint8_t good[2] = {0xBE, 0xEF};
    r = sht_crc8(good, 2);
    snprintf(line, sizeof(line), "CRC(BEEF) = 0x%02X, expect 0x92: %s\r\n",
             (unsigned int)r, (r == 0x92) ? "PASS" : "FAIL");
    uart_puts(line);

    /* 2. one bit flipped, must NOT match the good CRC */
    const uint8_t bad[2] = {0xBE, 0xEE};
    r = sht_crc8(bad, 2);
    snprintf(line, sizeof(line), "CRC(BEEE) = 0x%02X, expect 0xA3: %s\r\n",
             (unsigned int)r, (r == 0xA3) ? "PASS" : "FAIL");
    uart_puts(line);

    /* 3. no bytes: result is just the initial value */
    r = sht_crc8(good, 0);
    snprintf(line, sizeof(line), "CRC(empty) = 0x%02X, expect 0xFF: %s\r\n",
             (unsigned int)r, (r == 0xFF) ? "PASS" : "FAIL");
    uart_puts(line);
}

static void check_i32(const char *label, int32_t got, int32_t expect){

	char line[64];
	snprintf(line, sizeof(line), "%s = %ld, expect %ld: %s\r\n", label, (long)got, (long)expect, (got == expect) ? "PASS" : "FAIL");
	uart_puts(line);

}

static void stc31_selftest(void)
{
    check_i32("ppm(32768)",  stc31_raw_to_ppm(32768), 500000);
    check_i32("ppm(16384)",  stc31_raw_to_ppm(16384), 0);
    check_i32("ppm(17695)",  stc31_raw_to_ppm(17695), 40008);
    check_i32("rh(50%)",     stc31_rh_to_input(50000), 32767);
    check_i32("temp(25C)",   stc31_temp_to_input(25000), 5000);
    check_i32("temp(-10C)",  stc31_temp_to_input(-10000), -2000);
}

static void sht45_selftest(void){
	check_i32("rh_raw(0)",     sht45_raw_to_mrh(0),      0);
	check_i32("rh_raw(3145)",  sht45_raw_to_mrh(3145),   0);       /* just below 0 %: clamp */
	check_i32("rh_raw(20000)", sht45_raw_to_mrh(20000),  32147);
	check_i32("rh_raw(32768)", sht45_raw_to_mrh(32768),  56500);
	check_i32("rh_raw(65535)", sht45_raw_to_mrh(65535),  100000);  /* clamp from 119000 */
}

#endif




void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *hrtc)
{

	wake_flag = 1;

}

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
#ifdef USE_FULL_ASSERT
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
