#include <sys/stat.h>
#include <stdlib.h>
#include <errno.h>
#include <stdio.h>
#include <signal.h>
#include <time.h>
#include <sys/time.h>
#include <sys/times.h>
#include "stm32f4xx_hal.h"

extern UART_HandleTypeDef huart1; // Biến UART1 của bạn ở file main.c

// Đây là hàm giải quyết tận gốc cảnh báo "_write is not implemented"
__attribute__((weak)) int _write(int file, char *ptr, int len)
{
    int DataIdx;
    for (DataIdx = 0; DataIdx < len; DataIdx++)
    {
        HAL_UART_Transmit(&huart1, (uint8_t *)&ptr[DataIdx], 1, HAL_MAX_DELAY);
    }
    return len;
}

// Bịt miệng nốt các hàm rác rưởi khác
__attribute__((weak)) int _close(int file) { return -1; }
__attribute__((weak)) int _fstat(int file, struct stat *st) { st->st_mode = S_IFCHR; return 0; }
__attribute__((weak)) int _isatty(int file) { return 1; }
__attribute__((weak)) int _lseek(int file, int ptr, int dir) { return 0; }
__attribute__((weak)) int _read(int file, char *ptr, int len) { return 0; }
__attribute__((weak)) void _exit(int status) { while (1) {} }
__attribute__((weak)) void _kill(int pid, int sig) { return; }
__attribute__((weak)) int _getpid(void) { return 1; }
