#ifndef MAX30102_H
#define MAX30102_H

#include "stm32f4xx_hal.h"

// Địa chỉ I2C của MAX30102 (Đã dịch trái 1 bit cho STM32 HAL)
#define MAX30102_ADDRESS 0xAE

// Khai báo các hàm giao tiếp
void MAX30102_Init(I2C_HandleTypeDef *hi2c);
void MAX30102_Read_IR_RED(uint32_t *ir, uint32_t *red);

#endif /* MAX30102_H */
