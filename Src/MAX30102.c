#include "MAX30102.h"

I2C_HandleTypeDef *_hi2c;

// Hàm ghi 1 byte vào thanh ghi
void MAX30102_WriteReg(uint8_t reg, uint8_t value) {
    HAL_I2C_Mem_Write(_hi2c, MAX30102_ADDRESS, reg, 1, &value, 1, 100);
}

// Hàm đọc 1 byte từ thanh ghi
uint8_t MAX30102_ReadReg(uint8_t reg) {
    uint8_t val;
    HAL_I2C_Mem_Read(_hi2c, MAX30102_ADDRESS, reg, 1, &val, 1, 100);
    return val;
}

// Hàm khởi tạo cảm biến
void MAX30102_Init(I2C_HandleTypeDef *hi2c) {
    _hi2c = hi2c;

    // 1. Reset toàn bộ cảm biến
    MAX30102_WriteReg(0x09, 0x40);
    HAL_Delay(100);

    // 2. Cấu hình FIFO (Bộ đệm dữ liệu)
    // SMP_AVE = 1 (Không lấy trung bình), FIFO_ROLLOVER_EN = 1
    MAX30102_WriteReg(0x08, 0x1F);

    // 3. Cấu hình chế độ (Mode)
    // SpO2 Mode (Bật cả 2 đèn RED và IR)
    MAX30102_WriteReg(0x09, 0x03);

    // 4. Cấu hình SpO2
    // ADC Range = 4096nA, Sample Rate = 200Hz (để nhanh hơn Timer 125Hz), Pulse Width = 411us
    MAX30102_WriteReg(0x0A, 0x2F);

    // 5. Cấu hình dòng điện cho LED (Độ sáng)
    // Khoảng 7mA (0x24). Nếu đo qua da dày thì tăng lên 0x3F hoặc 0x7F
    MAX30102_WriteReg(0x0C, 0x24); // LED1 (RED)
    MAX30102_WriteReg(0x0D, 0x24); // LED2 (IR)

    // 6. Xóa con trỏ FIFO về 0
    MAX30102_WriteReg(0x04, 0x00); // FIFO WR PTR
    MAX30102_WriteReg(0x05, 0x00); // OVF
    MAX30102_WriteReg(0x06, 0x00); // FIFO RD PTR
}

// Hàm đọc dữ liệu Sóng mạch (PPG)
void MAX30102_Read_IR_RED(uint32_t *ir, uint32_t *red) {
    uint8_t temp[6];

    // Đọc liên tiếp 6 byte từ thanh ghi FIFO_DATA (0x07)
    HAL_I2C_Mem_Read(_hi2c, MAX30102_ADDRESS, 0x07, 1, temp, 6, 100);

    // Dịch bit để ghép thành số 32-bit (chỉ lấy 18 bit cuối chứa dữ liệu)
    *red = ((uint32_t)temp[0] << 16 | (uint32_t)temp[1] << 8 | temp[2]) & 0x03FFFF;
    *ir  = ((uint32_t)temp[3] << 16 | (uint32_t)temp[4] << 8 | temp[5]) & 0x03FFFF;
}
