#include "ili9341.h"
#include "main.h"

static SPI_HandleTypeDef *s_spi;

static inline void cs_low(void)  { HAL_GPIO_WritePin(CSX_GPIO_Port, CSX_Pin, GPIO_PIN_RESET); }
static inline void cs_high(void) { HAL_GPIO_WritePin(CSX_GPIO_Port, CSX_Pin, GPIO_PIN_SET); }
static inline void dc_cmd(void)  { HAL_GPIO_WritePin(WRX_DCX_GPIO_Port, WRX_DCX_Pin, GPIO_PIN_RESET); }
static inline void dc_data(void) { HAL_GPIO_WritePin(WRX_DCX_GPIO_Port, WRX_DCX_Pin, GPIO_PIN_SET); }

static void write_cmd(uint8_t cmd)
{
    dc_cmd();
    cs_low();
    if (HAL_SPI_Transmit(s_spi, &cmd, 1, 100) != HAL_OK) {
        HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET);
    }
    cs_high();
}

static void write_data(const uint8_t *data, uint16_t len)
{
    dc_data();
    cs_low();
    if (HAL_SPI_Transmit(s_spi, (uint8_t *)data, len, 100) != HAL_OK) {
        HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET);
    }
    cs_high();
}

static void write_data_byte(uint8_t b) { write_data(&b, 1); }

void ILI9341_Init(SPI_HandleTypeDef *hspi)
{
    s_spi = hspi;

    /* Make sure the L3GD20 gyro on the shared SPI5 bus is deselected. */
    HAL_GPIO_WritePin(NCS_MEMS_SPI_GPIO_Port, NCS_MEMS_SPI_Pin, GPIO_PIN_SET);
    cs_high();
    HAL_Delay(5);

    /* Vendor-specific: required by ST F429I-Disco BSP for this panel revision. */
    write_cmd(0xCA);
    { uint8_t d[] = { 0xC3, 0x08, 0x50 }; write_data(d, sizeof d); }

    /* Power Control B */
    write_cmd(0xCF);
    { uint8_t d[] = { 0x00, 0xC1, 0x30 }; write_data(d, sizeof d); }

    /* Power on sequence control */
    write_cmd(0xED);
    { uint8_t d[] = { 0x64, 0x03, 0x12, 0x81 }; write_data(d, sizeof d); }

    /* Driver timing control A */
    write_cmd(0xE8);
    { uint8_t d[] = { 0x85, 0x00, 0x78 }; write_data(d, sizeof d); }

    /* Power Control A */
    write_cmd(0xCB);
    { uint8_t d[] = { 0x39, 0x2C, 0x00, 0x34, 0x02 }; write_data(d, sizeof d); }

    /* Pump ratio control */
    write_cmd(0xF7);
    write_data_byte(0x20);

    /* Driver timing control B */
    write_cmd(0xEA);
    { uint8_t d[] = { 0x00, 0x00 }; write_data(d, sizeof d); }

    /* Frame Rate Control */
    write_cmd(0xB1);
    { uint8_t d[] = { 0x00, 0x1B }; write_data(d, sizeof d); }

    /* Display Function Control */
    write_cmd(0xB6);
    { uint8_t d[] = { 0x0A, 0xA2 }; write_data(d, sizeof d); }

    /* Power Control 1 */
    write_cmd(0xC0); write_data_byte(0x10);
    /* Power Control 2 */
    write_cmd(0xC1); write_data_byte(0x10);

    /* VCOM Control 1 */
    write_cmd(0xC5);
    { uint8_t d[] = { 0x45, 0x15 }; write_data(d, sizeof d); }
    /* VCOM Control 2 */
    write_cmd(0xC7); write_data_byte(0x90);

    /* Memory Access Control */
    write_cmd(0x36); write_data_byte(0xC8);

    /* Pixel Format Set: 16 bits/pixel */
    write_cmd(0x3A); write_data_byte(0x55);

    /* 3Gamma disable */
    write_cmd(0xF2); write_data_byte(0x00);

    /* RGB Interface Signal Control */
    write_cmd(0xB0); write_data_byte(0xC2);

    /* Display Function Control: RGB interface */
    write_cmd(0xB6);
    { uint8_t d[] = { 0x0A, 0xA7, 0x27, 0x04 }; write_data(d, sizeof d); }

    /* Column address set 0..239 */
    write_cmd(0x2A);
    { uint8_t d[] = { 0x00, 0x00, 0x00, 0xEF }; write_data(d, sizeof d); }
    /* Page address set 0..319 */
    write_cmd(0x2B);
    { uint8_t d[] = { 0x00, 0x00, 0x01, 0x3F }; write_data(d, sizeof d); }

    /* Interface Control: enable RGB interface */
    write_cmd(0xF6);
    { uint8_t d[] = { 0x01, 0x00, 0x06 }; write_data(d, sizeof d); }

    /* Memory write */
    write_cmd(0x2C);
    HAL_Delay(200);

    /* Gamma Set */
    write_cmd(0x26); write_data_byte(0x01);

    /* Positive gamma */
    write_cmd(0xE0);
    { uint8_t d[] = { 0x0F, 0x29, 0x24, 0x0C, 0x0E, 0x09, 0x4E, 0x78,
                      0x3C, 0x09, 0x13, 0x05, 0x17, 0x11, 0x00 };
      write_data(d, sizeof d); }
    /* Negative gamma */
    write_cmd(0xE1);
    { uint8_t d[] = { 0x00, 0x16, 0x1B, 0x04, 0x11, 0x07, 0x31, 0x33,
                      0x42, 0x05, 0x0C, 0x0A, 0x28, 0x2F, 0x0F };
      write_data(d, sizeof d); }

    /* Sleep out */
    write_cmd(0x11);
    HAL_Delay(120);

    /* Display ON */
    write_cmd(0x29);
    HAL_Delay(20);
}
