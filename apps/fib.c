#include "sakatsos_sdk.h"

int main(void) {
    printf("=== Fibonacci Generator (%s) ===\n", "MyOS SDK v1.0");

    uint64_t a = 0, b = 1;
    for (int i = 1; i <= 10; i++) {
        printf("  F(%d) = %u (hex: 0x%x)\n", (int64_t)i, b, b);
        uint64_t next = a + b;
        a = b;
        b = next;
        sleep_ms(80);
    }

    puts("Done! Playing fanfare...");
    beep(523);
    sleep_ms(220);
    beep(659);
    sleep_ms(220);
    beep(784);

    return 0;
}
