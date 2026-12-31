#include <stdint.h>

static void sys_print(const char *s) {
    __asm__ volatile (
        "mov $1, %%rax\n"
        "mov %0, %%rdi\n"
        "syscall\n"
        : : "r"(s) : "rax", "rdi", "rcx", "r11", "memory"
    );
}

static void sys_exit(void) {
    __asm__ volatile (
        "mov $3, %%rax\n"
        "syscall\n"
        : : : "rax", "rcx", "r11"
    );
}

// リンカで一番先頭(0x40000000)に配置されるエントリ関数
__attribute__((section(".text.entry")))
void _start(void) {
    int sum = 0;
    for (int i = 1; i <= 10; i++) {
        sum += i; // 55 になる
    }

    char buf[] = "[calc.bin] C User App computed 1+2+...+10 = 00\n";
    buf[44] = '0' + (sum / 10);
    buf[45] = '0' + (sum % 10);

    sys_print(buf);
    sys_exit();
    while (1) {}
}
