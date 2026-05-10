#ifndef __STMPE811_H
#define __STMPE811_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

/* I2C 7-bit address: 0x41 (8-bit form 0x82). */
#define STMPE811_I2C_ADDR  (0x41U << 1)

/* Returns 0 on success, non-zero on bus/ID error. */
uint8_t STMPE811_Init(I2C_HandleTypeDef *hi2c);

/* Returns 1 if a touch is currently active. Coordinate convention:
 *   X: 0..319 along the LCD's long (320 px) edge, increasing 0 -> X.
 *   Y: 0..239 along the LCD's short (240 px) edge.
 * Returns 0 otherwise (X/Y unchanged). */
uint8_t STMPE811_GetTouch(uint16_t *x, uint16_t *y);

#ifdef __cplusplus
}
#endif

#endif
