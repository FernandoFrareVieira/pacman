#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>

#define DISPLAY_WIDTH    240U
#define DISPLAY_HEIGHT   240U

#define COLOR_BLACK      0x0000U
#define COLOR_WHITE      0xFFFFU
#define COLOR_RED        0xF800U
#define COLOR_GREEN      0x07E0U
#define COLOR_BLUE       0x001FU
#define COLOR_YELLOW     0xFFE0U
#define COLOR_CYAN       0x07FFU
#define COLOR_MAGENTA    0xF81FU
#define COLOR_ORANGE     0xFD20U
#define COLOR_NAVY       0x000FU

void Display_Init(void);

void Display_FillScreen(uint16_t color);

void Display_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);

void Display_FillCircle(int16_t cx, int16_t cy, int16_t r, uint16_t color);

#endif