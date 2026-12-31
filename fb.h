#ifndef FB_H
#define FB_H

#include <stdint.h>

void fb_init(uint64_t addr, uint32_t width, uint32_t height, uint32_t pitch);
void fb_set_double_buffer(int enable);
void fb_flip(void);
int fb_is_ready(void);
uint32_t fb_get_width(void);
uint32_t fb_get_height(void);
uint32_t fb_getpixel(uint32_t x, uint32_t y);
void fb_putpixel(uint32_t x, uint32_t y, uint32_t color);
void fb_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);
void fb_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);
void fb_clear(uint32_t color);
void fb_draw_demo(void);

#endif
void fb_blit_rect(int x, int y, int w, int h);
void fb_putpixel_direct(int x, int y, uint32_t color);
