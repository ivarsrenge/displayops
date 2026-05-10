#include "stmpe811.h"

#define REG_CHIP_ID         0x00
#define REG_SYS_CTRL1       0x03
#define REG_SYS_CTRL2       0x04
#define REG_INT_STA         0x0B
#define REG_IO_AF           0x17
#define REG_ADC_CTRL1       0x20
#define REG_ADC_CTRL2       0x21
#define REG_TSC_CTRL        0x40
#define REG_TSC_CFG         0x41
#define REG_FIFO_TH         0x4A
#define REG_FIFO_STA        0x4B
#define REG_FIFO_SIZE       0x4C
#define REG_TSC_FRACT_XYZ   0x56
#define REG_TSC_I_DRIVE     0x58
#define REG_TSC_DATA_NON_INC 0xD7

#define TSC_CTRL_STATUS     0x80
#define TOUCH_PINS_MASK     0xF0  /* PIN4..PIN7 = XU/YU/XD/YD */

#define I2C_TIMEOUT         100U

static I2C_HandleTypeDef *s_i2c;

static HAL_StatusTypeDef wr8(uint8_t reg, uint8_t val)
{
    return HAL_I2C_Mem_Write(s_i2c, STMPE811_I2C_ADDR, reg,
                             I2C_MEMADD_SIZE_8BIT, &val, 1, I2C_TIMEOUT);
}

static HAL_StatusTypeDef rd8(uint8_t reg, uint8_t *val)
{
    return HAL_I2C_Mem_Read(s_i2c, STMPE811_I2C_ADDR, reg,
                            I2C_MEMADD_SIZE_8BIT, val, 1, I2C_TIMEOUT);
}

static HAL_StatusTypeDef rdN(uint8_t reg, uint8_t *buf, uint8_t n)
{
    return HAL_I2C_Mem_Read(s_i2c, STMPE811_I2C_ADDR, reg,
                            I2C_MEMADD_SIZE_8BIT, buf, n, I2C_TIMEOUT);
}

uint8_t STMPE811_Init(I2C_HandleTypeDef *hi2c)
{
    s_i2c = hi2c;

    /* Verify the chip is alive: ID register should read 0x0811. */
    uint8_t id[2];
    if (rdN(REG_CHIP_ID, id, 2) != HAL_OK) return 1;
    if (id[0] != 0x08 || id[1] != 0x11)   return 2;

    /* Soft reset: power down then bring back up. */
    if (wr8(REG_SYS_CTRL1, 0x02) != HAL_OK) return 3;
    HAL_Delay(10);
    if (wr8(REG_SYS_CTRL1, 0x00) != HAL_OK) return 3;
    HAL_Delay(2);

    /* Enable TSC and ADC clocks (clearing the OFF bits). */
    uint8_t ctrl2;
    if (rd8(REG_SYS_CTRL2, &ctrl2) != HAL_OK) return 4;
    ctrl2 &= ~0x07;  /* clear ADC_OFF | TSC_OFF | GPIO_OFF */
    if (wr8(REG_SYS_CTRL2, ctrl2) != HAL_OK) return 4;

    /* Route TSC pins to the touch controller (AF=0 for those pins). */
    uint8_t io_af;
    if (rd8(REG_IO_AF, &io_af) != HAL_OK) return 5;
    io_af &= ~TOUCH_PINS_MASK;
    if (wr8(REG_IO_AF, io_af) != HAL_OK) return 5;

    /* ADC: 12-bit, internal reference, sample time 80 cycles. */
    if (wr8(REG_ADC_CTRL1, 0x49) != HAL_OK) return 6;
    HAL_Delay(2);
    /* ADC clock = 3.25 MHz. */
    if (wr8(REG_ADC_CTRL2, 0x01) != HAL_OK) return 6;

    /* TSC config: 4-sample average, 500 us touch + panel-driver settling. */
    if (wr8(REG_TSC_CFG,      0x9A) != HAL_OK) return 7;
    /* FIFO threshold = 1 (any sample triggers). */
    if (wr8(REG_FIFO_TH,      0x01) != HAL_OK) return 7;
    /* Reset FIFO, then put it back in operating mode. */
    if (wr8(REG_FIFO_STA,     0x01) != HAL_OK) return 7;
    if (wr8(REG_FIFO_STA,     0x00) != HAL_OK) return 7;
    /* Z fractional/whole = 7/1. */
    if (wr8(REG_TSC_FRACT_XYZ, 0x01) != HAL_OK) return 7;
    /* TSC drive 50 mA. */
    if (wr8(REG_TSC_I_DRIVE,   0x01) != HAL_OK) return 7;
    /* Enable TSC, XYZ acquisition. */
    if (wr8(REG_TSC_CTRL,      0x01) != HAL_OK) return 7;
    /* Clear pending interrupts. */
    if (wr8(REG_INT_STA,       0xFF) != HAL_OK) return 7;

    return 0;
}

uint8_t STMPE811_GetTouch(uint16_t *x_out, uint16_t *y_out)
{
    uint8_t ctrl;
    if (rd8(REG_TSC_CTRL, &ctrl) != HAL_OK) return 0;
    if ((ctrl & TSC_CTRL_STATUS) == 0)      return 0;

    uint8_t fifo_size;
    if (rd8(REG_FIFO_SIZE, &fifo_size) != HAL_OK) return 0;
    if (fifo_size == 0)                          return 0;

    uint8_t d[4];
    if (rdN(REG_TSC_DATA_NON_INC, d, 4) != HAL_OK) return 0;

    uint32_t xyz = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16)
                 | ((uint32_t)d[2] << 8)  |  (uint32_t)d[3];
    uint16_t raw_x = (xyz >> 20) & 0x0FFF;   /* 12-bit X */
    uint16_t raw_y = (xyz >>  8) & 0x0FFF;   /* 12-bit Y */

    /* Map raw 12-bit ADC to LCD coordinates.
     * Convention: X = long (320 px) edge, increasing 0 -> 319, not inverted.
     *             Y = short (240 px) edge.
     * On this panel raw_y tracks the long edge (X), raw_x the short (Y).
     * The short-edge raw axis is inverted relative to the LCD,
     * so we flip raw_x to keep Y monotonic. */
    int32_t x_long = (int32_t)raw_y - 360;       /* ~0..3340 */
    int32_t y_short;
    if (raw_x <= 3000) y_short = 3870 - (int32_t)raw_x;
    else               y_short = 3800 - (int32_t)raw_x;

    x_long  /= 11;     /* ~0..320 */
    y_short /= 15;     /* ~0..240 */

    if (x_long  < 0)   x_long  = 0;
    if (x_long  > 319) x_long  = 319;
    if (y_short < 0)   y_short = 0;
    if (y_short > 239) y_short = 239;

    // direction
    x_long = 320 - x_long;

    *x_out = (uint16_t)x_long;
    *y_out = (uint16_t)y_short;

    /* Drain the FIFO so we're ready for the next sample. */
    wr8(REG_FIFO_STA, 0x01);
    wr8(REG_FIFO_STA, 0x00);
    /* Clear touch-detect interrupt bit. */
    wr8(REG_INT_STA, 0xFF);
    return 1;
}
