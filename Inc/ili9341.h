#ifndef __ILI9341_H
#define __ILI9341_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

#define ILI9341_WIDTH   240U
#define ILI9341_HEIGHT  320U

void ILI9341_Init(SPI_HandleTypeDef *hspi);

#ifdef __cplusplus
}
#endif

#endif
