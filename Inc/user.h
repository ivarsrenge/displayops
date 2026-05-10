#ifndef __USER_H
#define __USER_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

/* Clears the framebuffer, configures the user GPIOs, and paints the
 * initial 6-input / 6-output GUI. Call once after the LCD and touch
 * controller are up. */
void User_Init(void);

/* One iteration of the application loop:
 *  - Polls input pins, updates their cells if state changed.
 *  - Drives output pins from the current toggle state.
 *  - Handles a touch event (toggles the corresponding output cell).
 *
 * Pass touched=0 to indicate no active touch this tick (touch_x/touch_y
 * are then ignored). Coordinates use the STMPE811_GetTouch convention
 * (touch_x in 0..319 along the long edge, touch_y in 0..239 short edge). */
void User_Tick(uint16_t touch_x, uint16_t touch_y, uint8_t touched);

#ifdef __cplusplus
}
#endif

#endif
