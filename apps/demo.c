#include <stdint.h>

// .data セクション（初期値ありグローバル変数）
static const char *greeting = "[demo.elf] Real ELF64 C Program running in Ring 3!\n";
static int initialized_val = 42;

// .bss セクション（初期値なしグローバル変数 -> ELFローダが自動で0クリアする）
static int uninitialized_bss_array[16];

static void sys_print(const char *s) {
    __asm__ volatile (
        "mov $1, %%rax\n"
        "mov %0, %%rdi\n"
        "syscall\n"
        : : "r"(s) : "rax", "rdi", "rcx", "r11", "memory"
    );
}

static void sys_beep(uint64_t freq) {
    __asm__ volatile (
        "mov $2, %%rax\n"
        "mov %0, %%rdi\n"
        "syscall\n"
        : : "r"(freq) : "rax", "rdi", "rcx", "r11"
    );
}

static void sys_exit(void) {
    __asm__ volatile (
        "mov $3, %%rax\n"
        "syscall\n"
        : : : "rax", "rcx", "r11"
    );
}

void _start(void) {
    // .rodata の文字列をそのまま出力！
    sys_print(greeting);

    // .bss がちゃんと 0 に初期化されているか検証＋計算
    int total = initialized_val;
    for (int i = 0; i < 16; i++) {
        total += uninitialized_bss_array[i]; // 全部0なので total は 42 のまま
    }

    char result[] = "[demo.elf] .data + .bss check = 00 (OK!)\n";
    result[32] = '0' + (total / 10);
    result[33] = '0' + (total % 10);
    sys_print(result);

    sys_beep(784); // 784Hz (高いソ)
    sys_exit();
    while (1) {}
}
