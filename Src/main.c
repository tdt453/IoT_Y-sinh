/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include "network.h"
#include "network_data.h"
#include "MAX30102.h"
/* USER CODE END Includes */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;
I2C_HandleTypeDef hi2c1;
TIM_HandleTypeDef htim2;
UART_HandleTypeDef huart1;

/* USER CODE BEGIN PV */
// =========================================================
// CÁC CHỈ SỐ HIỆU CHUẨN
// =========================================================
#define SBP_OFFSET   -57.0f
#define DBP_OFFSET   3.0f
#define BPM_OFFSET   0.0f

// --- CÁC BIẾN CHO BỘ NHỚ AI ---
ai_handle network_handle = AI_HANDLE_NULL;
ai_u8 activations[AI_NETWORK_DATA_ACTIVATIONS_SIZE];
ai_buffer *ai_input;
ai_buffer *ai_output;

// --- CÁC BIẾN THU THẬP DỮ LIỆU ---
float ai_input_buffer[500];
volatile uint16_t sample_count = 0;
volatile uint8_t data_ready = 0;

// =========================================================
// CÁC BỘ ĐỆM CHO THUẬT TOÁN LỌC MƯỢT (CHỈ DÙNG CHO NHỊP TIM)
// =========================================================
#define AVG_SAMPLES_BPM 40  // 40 mẫu cho Nhịp tim (Cực kỳ mượt)

float buffer_bpm[AVG_SAMPLES_BPM] = {0};
int avg_idx_bpm = 0;
uint8_t buffer_filled_bpm = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_I2C1_Init(void);
static void MX_TIM2_Init(void);
static void MX_USART1_UART_Init(void);

/* USER CODE BEGIN 0 */
#ifdef __GNUC__
  #define PUTCHAR_PROTOTYPE int __io_putchar(int ch)
#else
  #define PUTCHAR_PROTOTYPE int fputc(int ch, FILE *f)
#endif

PUTCHAR_PROTOTYPE
{
  HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 100);
  return ch;
}
/* USER CODE END 0 */

int main(void)
{
  HAL_Init();
  SystemClock_Config();

  MX_GPIO_Init();
  MX_ADC1_Init();
  MX_I2C1_Init();
  MX_TIM2_Init();
  MX_USART1_UART_Init();

  /* USER CODE BEGIN 2 */
  __HAL_RCC_CRC_CLK_ENABLE();

  printf("\r\n========================================\r\n");
  printf("   KHOI DONG HE THONG Y SINH AI (KMA)\r\n");
  printf("========================================\r\n");

  printf("-> Dang khoi tao MAX30102...\r\n");
  MAX30102_Init(&hi2c1);

  printf("-> Dang khoi tao Mang AI...\r\n");
  ai_network_create(&network_handle, AI_NETWORK_DATA_CONFIG);
  ai_network_params ai_params = AI_NETWORK_PARAMS_INIT(
      AI_NETWORK_DATA_WEIGHTS(ai_network_data_weights_get()),
      AI_NETWORK_DATA_ACTIVATIONS(activations)
  );
  ai_network_init(network_handle, &ai_params);

  ai_input = ai_network_inputs_get(network_handle, NULL);
  ai_output = ai_network_outputs_get(network_handle, NULL);

  printf("-> He thong san sang! Bat dau lay mau (125Hz)...\r\n");
  HAL_TIM_Base_Start_IT(&htim2);
  /* USER CODE END 2 */

  while (1)
  {
      if (data_ready == 1) {
          // =========================================================
          // 1. QUÉT DỮ LIỆU ĐỂ TÌM BIÊN ĐỘ CỦA CẢ 2 SÓNG
          // =========================================================
          float ppg_max = -999999, ppg_min = 999999;
          float ecg_max = -999999, ecg_min = 999999;

          for(int i = 0; i < 250; i++) {
              float ecg_val = ai_input_buffer[i * 2];
              float ppg_val = ai_input_buffer[i * 2 + 1];

              if(ecg_val > ecg_max) ecg_max = ecg_val;
              if(ecg_val < ecg_min) ecg_min = ecg_val;

              if(ppg_val > ppg_max) ppg_max = ppg_val;
              if(ppg_val < ppg_min) ppg_min = ppg_val;
          }

          // Tính biên độ sóng điện tim (Nhận diện tay chạm mặt trên)
          float ecg_amplitude = ecg_max - ecg_min;

          // Kiểm tra tay chạm cảm biến quang (Đang đeo mặt dưới)
          uint32_t ir_val = 0, red_val = 0;
          MAX30102_Read_IR_RED(&ir_val, &red_val);

          float final_bpm = 0;
          float final_sys = 0;
          float final_dia = 0;
          uint8_t status_nguy_hiem = 0;

          // =========================================================
          // 2. LOGIC SMARTWATCH: ĐANG ĐEO ĐỒNG HỒ
          // =========================================================
          if (ir_val > 30000) {

              // --- A. ĐẾM NHỊP TIM BẰNG SÓNG QUANG PPG (MAX30102) ---
              float threshold_ppg = ppg_max - 0.40 * (ppg_max - ppg_min);
              int peak_count = 0;
              int last_peak_idx = -45;

              for(int i = 0; i < 250; i++) {
                  float ppg_val = ai_input_buffer[i * 2 + 1];
                  if(ppg_val > threshold_ppg && (i - last_peak_idx) > 45) {
                      peak_count++;
                      last_peak_idx = i;
                  }
              }

              float raw_bpm = (peak_count * 30) + BPM_OFFSET;

              // Đưa vào bộ đệm 40 MẪU để lọc SIÊU MƯỢT Nhịp tim
              buffer_bpm[avg_idx_bpm] = raw_bpm;
              avg_idx_bpm++;
              if (avg_idx_bpm >= AVG_SAMPLES_BPM) {
                  avg_idx_bpm = 0;
                  buffer_filled_bpm = 1;
              }

              float sum_bpm = 0;
              int count_bpm = buffer_filled_bpm ? AVG_SAMPLES_BPM : avg_idx_bpm;
              for(int i = 0; i < count_bpm; i++) {
                  sum_bpm += buffer_bpm[i];
              }
              final_bpm = sum_bpm / count_bpm;

              // --- B. ĐO HUYẾT ÁP BẰNG AI (TỨC THỜI) MÀ KHÔNG LỌC MƯỢT ---
              if (ecg_amplitude > 300.0f) {

                  ai_input[0].data = ai_input_buffer;
                  ai_network_run(network_handle, &ai_input[0], &ai_output[0]);
                  float *out_array_0 = (float *)ai_output[0].data;
                  float *out_array_1 = (float *)ai_output[1].data;
                  float raw_sys, raw_dia, current_alert;

                  if (ai_output[0].size == 2) {
                      raw_sys = out_array_0[0]; raw_dia = out_array_0[1]; current_alert = out_array_1[0];
                  } else {
                      current_alert = out_array_0[0]; raw_sys = out_array_1[0]; raw_dia = out_array_1[1];
                  }

                  // Gán trực tiếp giá trị tức thời (Real-time) kèm số hiệu chuẩn
                  final_sys = raw_sys + SBP_OFFSET;
                  final_dia = raw_dia + DBP_OFFSET;

                  // Báo động rủi ro tức thời
                  if (current_alert > 0.6 || final_sys > 145 || final_sys < 85 || final_dia > 95 || final_dia < 55 || final_bpm > 130 || final_bpm < 50) {
                      status_nguy_hiem = 1;
                  }
              }
              else {
                  // Đeo nhưng KHÔNG chạm ngón tay
                  final_sys = 0;
                  final_dia = 0;
              }
          }
          else {
              // THÁO THIẾT BỊ KHỎI TAY -> Xóa toàn bộ bộ đệm nhịp tim
              avg_idx_bpm = 0; buffer_filled_bpm = 0;
              final_bpm = 0;
              final_sys = 0;
              final_dia = 0;
          }

          // =========================================================
          // 3. IN KẾT QUẢ TERMINAL VÀ GỬI UART SANG ESP32
          // =========================================================
          printf("\r\n[ KET QUA Y SINH ]\r\n");
          if (ir_val > 30000) {
              printf(" + Nhip Tim : %.1f BPM (MAX30102 - Filter 40)\r\n", final_bpm);
              if (ecg_amplitude > 300.0f) {
                  printf(" + Huyet Ap : %.1f / %.1f mmHg (Real-time)\r\n", final_sys, final_dia);
                  if (status_nguy_hiem == 1) printf(" + Tinh trang: !!! NGUY HIEM !!!\r\n");
                  else printf(" + Tinh trang: On dinh\r\n");
              } else {
                  printf(" + Huyet Ap : --- (Cham ngon tay de do)\r\n");
              }
          } else {
              printf(" -> THIET BI DA DUOC THAO KHOI TAY <-\r\n");
          }
          printf("--------------------------------------\r\n");

          // Đóng gói JSON UART sang ESP32
          char esp_tx_buffer[60];
          sprintf(esp_tx_buffer, "*%.1f,%.1f,%.1f,%d#\n", final_bpm, final_sys, final_dia, status_nguy_hiem);
          HAL_UART_Transmit(&huart1, (uint8_t*)esp_tx_buffer, strlen(esp_tx_buffer), 100);

          // RESET LƯỢT ĐO TIẾP THEO
          sample_count = 0;
          data_ready = 0;
          HAL_TIM_Base_Start_IT(&htim2);
      }
  }
}

// ... CÁC HÀM CẤU HÌNH BÊN DƯỚI GIỮ NGUYÊN (KHÔNG ĐỔI) ...
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 96;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_ADC1_Init(void)
{
  ADC_ChannelConfTypeDef sConfig = {0};
  hadc1.Instance = ADC1;
  hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc1.Init.Resolution = ADC_RESOLUTION_12B;
  hadc1.Init.ScanConvMode = DISABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 1;
  hadc1.Init.DMAContinuousRequests = DISABLE;
  hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }
  sConfig.Channel = ADC_CHANNEL_0;
  sConfig.Rank = 1;
  sConfig.SamplingTime = ADC_SAMPLETIME_3CYCLES;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_I2C1_Init(void)
{
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 400000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_TIM2_Init(void)
{
  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 95;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 7999;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_USART1_UART_Init(void)
{
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_GPIO_Init(void)
{
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
    if (htim->Instance == TIM2) {
        if (sample_count < 250) {
            HAL_ADC_Start(&hadc1);
            HAL_ADC_PollForConversion(&hadc1, 1);
            uint32_t raw_ecg = HAL_ADC_GetValue(&hadc1);

            uint32_t ir_val = 0, red_val = 0;
            MAX30102_Read_IR_RED(&ir_val, &red_val);

            ai_input_buffer[sample_count * 2]     = (float)raw_ecg;
            ai_input_buffer[sample_count * 2 + 1] = (float)ir_val;
            sample_count++;
        }
        else {
            data_ready = 1;
            HAL_TIM_Base_Stop_IT(&htim2);
        }
    }
}

void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
}
#endif /* USE_FULL_ASSERT */
