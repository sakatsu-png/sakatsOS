#ifndef SAKATSOS_SDK_H
#define SAKATSOS_SDK_H

#include <stdint.h>
#include <stdarg.h>

static inline void sys_print_raw(const char *s) {
    __asm__ volatile (
        "mov $1, %%rax\n"
        "mov %0, %%rdi\n"
        "syscall\n"
        : : "r"(s) : "rax", "rdi", "rcx", "r11", "memory"
    );
}

static inline void beep(uint32_t freq_hz) {
    __asm__ volatile (
        "mov $2, %%rax\n"
        "mov %0, %%rdi\n"
        "syscall\n"
        : : "r"((uint64_t)freq_hz) : "rax", "rdi", "rcx", "r11"
    );
}

static inline void exit(int code) {
    (void)code;
    __asm__ volatile (
        "mov $3, %%rax\n"
        "syscall\n"
        : : : "rax", "rcx", "r11"
    );
    while (1) {}
}

static inline uint64_t rdtsc(void) {
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static inline void sleep_ms(uint64_t ms) {
    uint64_t target = rdtsc() + ms * 2000000ULL;
    while (rdtsc() < target) {
        __asm__ volatile ("pause");
    }
}

static inline void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color) {
    uint64_t a1 = x, a2 = y, a3 = w, a4 = h, a5 = color;
    __asm__ volatile (
        "mov $5, %%rax\n"
        "mov %0, %%rdi\n"
        "mov %1, %%rsi\n"
        "mov %2, %%rdx\n"
        "mov %3, %%r10\n"
        "mov %4, %%r8\n"
        "syscall\n"
        :
        : "g"(a1), "g"(a2), "g"(a3), "g"(a4), "g"(a5)
        : "rax", "rdi", "rsi", "rdx", "r10", "r8", "rcx", "r11", "memory"
    );
}

static inline void draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color) {
    if (w == 0 || h == 0) return;
    fill_rect(x, y, w, 1, color);
    fill_rect(x, y + h - 1, w, 1, color);
    fill_rect(x, y, 1, h, color);
    fill_rect(x + w - 1, y, 1, h, color);
}

static inline void gfx_flip(void) {
    __asm__ volatile (
        "mov $13, %%rax\n"
        "syscall\n"
        : : : "rax", "rcx", "r11", "memory"
    );
}

static inline void gfx_clear(uint32_t color) {
    __asm__ volatile (
        "mov $6, %%rax\n"
        "mov %0, %%rdi\n"
        "syscall\n"
        : : "r"((uint64_t)color) : "rax", "rdi", "rcx", "r11"
    );
}

static inline void draw_text(int x, int y, const char *str, uint32_t color) {
    uint64_t a1 = (uint64_t)x, a2 = (uint64_t)y, a3 = (uint64_t)str, a4 = (uint64_t)color;
    __asm__ volatile (
        "mov $8, %%rax\n"
        "mov %0, %%rdi\n"
        "mov %1, %%rsi\n"
        "mov %2, %%rdx\n"
        "mov %3, %%r10\n"
        "syscall\n"
        :
        : "g"(a1), "g"(a2), "g"(a3), "g"(a4)
        : "rax", "rdi", "rsi", "rdx", "r10", "rcx", "r11", "memory"
    );
}

static inline void get_mouse(int *x, int *y, int *left_btn) {
    uint64_t ret;
    __asm__ volatile (
        "mov $12, %%rax\n"
        "syscall\n"
        : "=a"(ret)
        :
        : "rcx", "r11", "memory"
    );
    if (x) *x = (int)(ret & 0xFFFF);
    if (y) *y = (int)((ret >> 16) & 0xFFFF);
    if (left_btn) *left_btn = (int)((ret >> 32) & 1);
}

static inline int http_get(const char *domain, char *out_buf, int max_len) {
    uint64_t ret;
    uint64_t a1 = (uint64_t)domain, a2 = (uint64_t)out_buf, a3 = (uint64_t)max_len;
    __asm__ volatile (
        "mov $14, %%rax\n"
        "mov %1, %%rdi\n"
        "mov %2, %%rsi\n"
        "mov %3, %%rdx\n"
        "syscall\n"
        : "=a"(ret)
        : "g"(a1), "g"(a2), "g"(a3)
        : "rdi", "rsi", "rdx", "rcx", "r11", "memory"
    );
    return (int)ret;
}

static inline char getkey(void) {
    uint64_t ret;
    __asm__ volatile (
        "mov $7, %%rax\n"
        "syscall\n"
        : "=a"(ret)
        :
        : "rcx", "r11", "memory"
    );
    return (char)(ret & 0xFF);
}

static inline int file_get_name(int index, char *out_name) {
    uint64_t ret;
    uint64_t a1 = (uint64_t)index, a2 = (uint64_t)out_name;
    __asm__ volatile (
        "mov $9, %%rax\n"
        "mov %1, %%rdi\n"
        "mov %2, %%rsi\n"
        "syscall\n"
        : "=a"(ret)
        : "g"(a1), "g"(a2)
        : "rdi", "rsi", "rcx", "r11", "memory"
    );
    return (int)ret;
}

static inline int file_read(const char *filename, char *out_buf, uint64_t max_len) {
    uint64_t ret;
    uint64_t a1 = (uint64_t)filename, a2 = (uint64_t)out_buf, a3 = max_len;
    __asm__ volatile (
        "mov $10, %%rax\n"
        "mov %1, %%rdi\n"
        "mov %2, %%rsi\n"
        "mov %3, %%rdx\n"
        "syscall\n"
        : "=a"(ret)
        : "g"(a1), "g"(a2), "g"(a3)
        : "rdi", "rsi", "rdx", "rcx", "r11", "memory"
    );
    return (int)ret;
}

static inline int file_save(const char *filename, const char *content) {
    uint64_t ret;
    uint64_t a1 = (uint64_t)filename, a2 = (uint64_t)content;
    __asm__ volatile (
        "mov $11, %%rax\n"
        "mov %1, %%rdi\n"
        "mov %2, %%rsi\n"
        "syscall\n"
        : "=a"(ret)
        : "g"(a1), "g"(a2)
        : "rdi", "rsi", "rcx", "r11", "memory"
    );
    return (int)ret;
}

static inline char getchar(void) {
    char c = 0;
    while ((c = getkey()) == 0) {
        __asm__ volatile ("pause");
    }
    return c;
}

static inline uint64_t strlen(const char *s) {
    uint64_t n = 0;
    while (s[n]) n++;
    return n;
}

static inline void puts(const char *s) {
    sys_print_raw(s);
    sys_print_raw("\n");
}

static void printf(const char *fmt, ...) {
    char out[512];
    int pos = 0;
    va_list args;
    va_start(args, fmt);
    for (int i = 0; fmt[i] != '\0' && pos < 500; i++) {
        if (fmt[i] != '%') { out[pos++] = fmt[i]; continue; }
        i++;
        if (fmt[i] == '\0') break;
        if (fmt[i] == 's') {
            const char *s = va_arg(args, const char *);
            if (!s) s = "(null)";
            while (*s && pos < 500) out[pos++] = *s++;
        } else if (fmt[i] == 'c') {
            out[pos++] = (char)va_arg(args, int);
        } else if (fmt[i] == 'd') {
            int64_t v = va_arg(args, int64_t);
            if (v < 0) { out[pos++] = '-'; v = -v; }
            char tmp[24]; int t = 0;
            if (v == 0) tmp[t++] = '0';
            while (v > 0) { tmp[t++] = '0' + (v % 10); v /= 10; }
            while (t > 0 && pos < 500) out[pos++] = tmp[--t];
        } else if (fmt[i] == 'u') {
            uint64_t v = va_arg(args, uint64_t);
            char tmp[24]; int t = 0;
            if (v == 0) tmp[t++] = '0';
            while (v > 0) { tmp[t++] = '0' + (v % 10); v /= 10; }
            while (t > 0 && pos < 500) out[pos++] = tmp[--t];
        } else if (fmt[i] == 'x') {
            uint64_t v = va_arg(args, uint64_t);
            const char *hex = "0123456789abcdef";
            char tmp[16]; int t = 0;
            if (v == 0) tmp[t++] = '0';
            while (v > 0) { tmp[t++] = hex[v & 0xF]; v >>= 4; }
            while (t > 0 && pos < 500) out[pos++] = tmp[--t];
        } else if (fmt[i] == '%') {
            out[pos++] = '%';
        }
    }
    va_end(args);
    out[pos] = '\0';
    sys_print_raw(out);
}

int main(void);

__attribute__((section(".text.entry")))
void _start(void) {
    int ret = main();
    exit(ret);
}

#endif
