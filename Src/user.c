#include "user.h"
#include "main.h"
#include <string.h>

/* ---------- LCD framebuffer geometry ---------------------------------- */

#define FB_ADDR     0xD0000000U
#define FB_W        240U   /* columns, short edge */
#define FB_H        320U   /* rows, long edge */

/* "UI" coords are the touch convention: ux is the long axis (0..319),
 * uy is the short axis (0..239). The framebuffer is portrait, so a UI
 * pixel at (ux, uy) lands in fb[ux * FB_W + uy]. */

/* ---------- Layout ---------------------------------------------------- */

#define HEADER_H    28
#define ROW_COUNT   6
#define ROW_H       ((FB_H - HEADER_H) / ROW_COUNT)   /* = 48 */
#define COL_SPLIT   (FB_W / 2)                        /* = 120 */
#define CELL_PAD    3

/* Colors (RGB565). */
#define COL_BG       0x18C3   /* dark gray */
#define COL_HEADER   0x0269   /* dark blue/teal */
#define COL_BORDER   0xFFFF   /* white */
#define COL_DIVIDER  0x528A   /* gray */
#define COL_IN_LO    0x4208   /* dim red */
#define COL_IN_HI    0x07E0   /* bright green */
#define COL_OUT_LO   0x2104   /* dim slate */
#define COL_OUT_HI   0xFD20   /* orange */

/* ---------- Pin tables ------------------------------------------------ */

typedef struct {
    GPIO_TypeDef *port;
    uint16_t      pin;
    uint32_t      pull;     /* GPIO_PULLUP / GPIO_PULLDOWN / GPIO_NOPULL */
} PinDef;

static const PinDef inputs[ROW_COUNT] = {
    { GPIOA, GPIO_PIN_0, GPIO_PULLDOWN }, /* B1 (pressed = HIGH) */
    { GPIOE, GPIO_PIN_2, GPIO_PULLUP   },
    { GPIOE, GPIO_PIN_3, GPIO_PULLUP   },
    { GPIOE, GPIO_PIN_4, GPIO_PULLUP   },
    { GPIOE, GPIO_PIN_5, GPIO_PULLUP   },
    { GPIOE, GPIO_PIN_6, GPIO_PULLUP   },
};

static const PinDef outputs[ROW_COUNT] = {
    { GPIOG, GPIO_PIN_13, GPIO_NOPULL }, /* LD3 green */
    { GPIOG, GPIO_PIN_14, GPIO_NOPULL }, /* LD4 red */
    { GPIOC, GPIO_PIN_8,  GPIO_NOPULL },
    { GPIOD, GPIO_PIN_4,  GPIO_NOPULL },
    { GPIOD, GPIO_PIN_5,  GPIO_NOPULL },
    { GPIOD, GPIO_PIN_7,  GPIO_NOPULL },
};

static uint8_t in_state[ROW_COUNT];
static uint8_t out_state[ROW_COUNT];

/* ---------- Framebuffer drawing -------------------------------------- */

static volatile uint16_t * const fb = (volatile uint16_t *)FB_ADDR;

static void fb_clear(uint16_t color)
{
    uint32_t n = FB_W * FB_H;
    for (uint32_t i = 0; i < n; ++i) fb[i] = color;
}

static void fb_fill(int ux, int uy, int w, int h, uint16_t color)
{
    if (ux < 0)             { w += ux; ux = 0; }
    if (uy < 0)             { h += uy; uy = 0; }
    if (ux + w > (int)FB_H) w = FB_H - ux;
    if (uy + h > (int)FB_W) h = FB_W - uy;
    if (w <= 0 || h <= 0)   return;
    for (int x = ux; x < ux + w; ++x) {
        volatile uint16_t *row = &fb[x * FB_W];
        for (int y = uy; y < uy + h; ++y) row[y] = color;
    }
}

static void fb_rect(int ux, int uy, int w, int h, uint16_t color)
{
    fb_fill(ux,         uy,         w, 1, color);
    fb_fill(ux + w - 1, uy,         1, h, color);
    fb_fill(ux,         uy + h - 1, w, 1, color);
    fb_fill(ux,         uy,         1, h, color);
}

/* ---------- Tiny 3x5 digit font (for row labels 0..9) ----------------- */

static const uint8_t digit_font[10][5] = {
    {0x7,0x5,0x5,0x5,0x7}, /* 0 */
    {0x2,0x6,0x2,0x2,0x7}, /* 1 */
    {0x7,0x1,0x7,0x4,0x7}, /* 2 */
    {0x7,0x1,0x3,0x1,0x7}, /* 3 */
    {0x5,0x5,0x7,0x1,0x1}, /* 4 */
    {0x7,0x4,0x7,0x1,0x7}, /* 5 */
    {0x7,0x4,0x7,0x5,0x7}, /* 6 */
    {0x7,0x1,0x1,0x1,0x1}, /* 7 */
    {0x7,0x5,0x7,0x5,0x7}, /* 8 */
    {0x7,0x5,0x7,0x1,0x7}, /* 9 */
};

/* Draw a digit scaled by `s`: glyph occupies 3*s x 5*s pixels. */
static void draw_digit(int ux, int uy, uint8_t d, uint8_t s, uint16_t color)
{
    if (d > 9) return;
    for (int row = 0; row < 5; ++row) {
        uint8_t bits = digit_font[d][row];
        for (int col = 0; col < 3; ++col) {
            if (bits & (1 << (2 - col))) {
                fb_fill(ux + row * s, uy + col * s, s, s, color);
            }
        }
    }
}

/* ---------- GPIO setup ------------------------------------------------ */

static void gpio_init(void)
{
    /* Ensure all needed clocks are on (most are already enabled by HAL,
     * but enabling twice is harmless). */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();

    GPIO_InitTypeDef g = {0};
    g.Mode  = GPIO_MODE_INPUT;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    for (int i = 0; i < ROW_COUNT; ++i) {
        g.Pin  = inputs[i].pin;
        g.Pull = inputs[i].pull;
        HAL_GPIO_Init(inputs[i].port, &g);
    }

    g.Mode  = GPIO_MODE_OUTPUT_PP;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    g.Pull  = GPIO_NOPULL;
    for (int i = 0; i < ROW_COUNT; ++i) {
        g.Pin = outputs[i].pin;
        HAL_GPIO_Init(outputs[i].port, &g);
        HAL_GPIO_WritePin(outputs[i].port, outputs[i].pin, GPIO_PIN_RESET);
    }
}

/* ---------- Cell drawing --------------------------------------------- */

static void cell_bounds(int row, int col, int *ux, int *uy, int *w, int *h)
{
    *ux = HEADER_H + row * ROW_H + CELL_PAD;
    *uy = (col == 0) ? CELL_PAD : (COL_SPLIT + CELL_PAD);
    *w  = ROW_H   - 2 * CELL_PAD;
    *h  = COL_SPLIT - 2 * CELL_PAD;
}

static void draw_cell(int row, int col, uint16_t fill)
{
    int ux, uy, w, h;
    cell_bounds(row, col, &ux, &uy, &w, &h);
    fb_fill(ux, uy, w, h, fill);
    fb_rect(ux, uy, w, h, COL_BORDER);
    /* Row index in the corner so you can tell which is which. */
    draw_digit(ux + 4, uy + 4, (uint8_t)row, 3, COL_BORDER);
}

static void draw_input_cell(int row)
{
    draw_cell(row, 0, in_state[row] ? COL_IN_HI : COL_IN_LO);
}

static void draw_output_cell(int row)
{
    draw_cell(row, 1, out_state[row] ? COL_OUT_HI : COL_OUT_LO);
}

static void draw_header(void)
{
    fb_fill(0, 0, HEADER_H, FB_W, COL_HEADER);
    /* Vertical divider down the center. */
    fb_fill(HEADER_H, COL_SPLIT - 1, FB_H - HEADER_H, 2, COL_DIVIDER);
    /* "I" and "O" markers in the header (drawn with rectangles). */
    /* Left half: "I" at center of left header. */
    int cy_left  = COL_SPLIT / 2 - 2;
    int cy_right = COL_SPLIT + COL_SPLIT / 2 - 2;
    int cx       = (HEADER_H - 14) / 2;
    /* I */
    fb_fill(cx,      cy_left,     2, 5, COL_BORDER);
    fb_fill(cx + 12, cy_left,     2, 5, COL_BORDER);
    fb_fill(cx + 2,  cy_left + 1, 12, 3, COL_BORDER);
    /* O */
    fb_rect(cx, cy_right - 1, 14, 7, COL_BORDER);
    fb_rect(cx + 1, cy_right, 12, 5, COL_BORDER);
}

/* ---------- Input / output update -------------------------------------- */

static void apply_output(int row)
{
    HAL_GPIO_WritePin(outputs[row].port, outputs[row].pin,
                      out_state[row] ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static uint8_t read_input(int row)
{
    return (HAL_GPIO_ReadPin(inputs[row].port, inputs[row].pin) == GPIO_PIN_SET)
           ? 1u : 0u;
}

/* ---------- Public API ------------------------------------------------ */

void User_Init(void)
{
    gpio_init();
    memset(in_state,  0, sizeof in_state);
    memset(out_state, 0, sizeof out_state);

    fb_clear(COL_BG);
    draw_header();
    for (int i = 0; i < ROW_COUNT; ++i) {
        in_state[i] = read_input(i);
        draw_input_cell(i);
        draw_output_cell(i);
        apply_output(i);
    }
}

static uint8_t prev_touch;

void User_Tick(uint16_t tx, uint16_t ty, uint8_t touched)
{
    /* Refresh inputs every tick. */
    for (int i = 0; i < ROW_COUNT; ++i) {
        uint8_t s = read_input(i);
        if (s != in_state[i]) {
            in_state[i] = s;
            draw_input_cell(i);
        }
    }

    /* Edge-detect a fresh press so each tap toggles only once. */
    if (touched && !prev_touch) {
        if (tx >= HEADER_H && tx < FB_H) {
            int row = ((int)tx - HEADER_H) / ROW_H;
            if (row >= 0 && row < ROW_COUNT) {
                if (ty >= COL_SPLIT) {
                    /* Right half = output column: toggle. */
                    out_state[row] ^= 1;
                    apply_output(row);
                    draw_output_cell(row);
                }
            }
        }
    }
    prev_touch = touched;
}
