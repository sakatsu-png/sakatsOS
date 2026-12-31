#ifndef VGA_H
#define VGA_H

#include <stdint.h>

void enable_cursor(uint8_t cursor_start, uint8_t cursor_end);
void update_cursor(int row, int col);
void clear_screen(uint8_t color);
void putchar_color(char c, uint8_t color);
void print(const char *str, uint8_t color);
void print_uint(uint64_t num, uint8_t color);
void print_hex(uint64_t num, uint8_t color);

// 任意ピクセル座標 (px, py) への透過文字列描画API
void fb_draw_char(int px, int py, char c, uint32_t rgb_color);
void fb_draw_string(int px, int py, const char *str, uint32_t rgb_color);

#endif
