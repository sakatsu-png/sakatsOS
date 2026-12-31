#include "fb.h"
#include "heap.h"

static uint32_t *fb_addr = 0;
static uint32_t *back_buffer = 0;
static int use_double_buffer = 0;
static uint32_t fb_width = 0;
static uint32_t fb_height = 0;
static uint32_t fb_pitch = 0;

void fb_init(uint64_t addr, uint32_t width, uint32_t height, uint32_t pitch) {
    fb_addr = (uint32_t *)addr;
    fb_width = width;
    fb_height = height;
    fb_pitch = pitch;
    if (!back_buffer && width > 0 && height > 0) {
        back_buffer = (uint32_t *)kmalloc((uint64_t)width * height * 4);
    }
}

void fb_set_double_buffer(int enable) {
    if (enable && back_buffer) {
        use_double_buffer = 1;
    } else {
        use_double_buffer = 0;
    }
}

void fb_flip(void) {
    if (!fb_addr || !back_buffer || !use_double_buffer) return;
    uint32_t stride = fb_pitch / 4;
    for (uint32_t y = 0; y < fb_height; y++) {
        uint32_t *dst_row = fb_addr + y * stride;
        uint32_t *src_row = back_buffer + y * fb_width;
        for (uint32_t x = 0; x < fb_width; x++) {
            dst_row[x] = src_row[x];
        }
    }
}

int fb_is_ready(void) { return fb_addr != 0; }
uint32_t fb_get_width(void) { return fb_width; }
uint32_t fb_get_height(void) { return fb_height; }

uint32_t fb_getpixel(uint32_t x, uint32_t y) {
    if (!fb_addr || x >= fb_width || y >= fb_height) return 0;
    if (use_double_buffer && back_buffer) {
        return back_buffer[y * fb_width + x];
    }
    return fb_addr[y * (fb_pitch / 4) + x];
}

void fb_putpixel(uint32_t x, uint32_t y, uint32_t color) {
    if (!fb_addr || x >= fb_width || y >= fb_height) return;
    if (use_double_buffer && back_buffer) {
        back_buffer[y * fb_width + x] = color;
    } else {
        fb_addr[y * (fb_pitch / 4) + x] = color;
    }
}

void fb_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color) {
    for (uint32_t dy = 0; dy < h; dy++) {
        for (uint32_t dx = 0; dx < w; dx++) {
            fb_putpixel(x + dx, y + dy, color);
        }
    }
}

void fb_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color) {
    for (uint32_t dx = 0; dx < w; dx++) {
        fb_putpixel(x + dx, y, color);
        fb_putpixel(x + dx, y + h - 1, color);
    }
    for (uint32_t dy = 0; dy < h; dy++) {
        fb_putpixel(x, y + dy, color);
        fb_putpixel(x + w - 1, y + dy, color);
    }
}

void fb_clear(uint32_t color) {
    fb_fill_rect(0, 0, fb_width, fb_height, color);
}

void fb_draw_demo(void) {
    fb_clear(0x00182232);
    fb_fill_rect(146, 106, 520, 380, 0x000B1018);
    fb_fill_rect(140, 100, 520, 380, 0x00E6ECF5);
    fb_fill_rect(140, 100, 520, 32,  0x002B5B84);
    fb_draw_rect(140, 100, 520, 380, 0x00FFFFFF);
    fb_fill_rect(632, 106, 20, 20, 0x00E04F5F);
}

void fb_blit_rect(int x, int y, int w, int h) {
    if (!back_buffer || !fb_addr) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)fb_width)  w = (int)fb_width - x;
    if (y + h > (int)fb_height) h = (int)fb_height - y;
    if (w <= 0 || h <= 0) return;

    for (int row = 0; row < h; row++) {
        uint32_t offset = (uint32_t)(y + row) * fb_width + (uint32_t)x;
        for (int col = 0; col < w; col++) {
            fb_addr[offset + col] = back_buffer[offset + col];
        }
    }
}

void fb_putpixel_direct(int x, int y, uint32_t color) {
    if (!fb_addr || x < 0 || y < 0 || x >= (int)fb_width || y >= (int)fb_height) return;
    fb_addr[(uint32_t)y * fb_width + (uint32_t)x] = color;
}
