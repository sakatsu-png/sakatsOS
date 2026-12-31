#include "sound.h"
#include "io.h"

extern volatile uint64_t ticks;
static volatile uint64_t sound_off_tick = 0;

void sleep_ticks(uint64_t wait_ticks) {
    uint64_t target = ticks + wait_ticks;
    while (ticks < target) {
        __asm__ volatile ("hlt");
    }
}

void play_sound(uint32_t frequency) {
    if (frequency == 0) return;

    uint32_t divisor = 1193180 / frequency;
    outb(0x43, 0xB6);
    outb(0x42, (uint8_t)(divisor & 0xFF));
    outb(0x42, (uint8_t)((divisor >> 8) & 0xFF));

    uint8_t tmp = inb(0x61);
    if ((tmp & 0x03) != 0x03) {
        outb(0x61, tmp | 0x03);
    }
}

void stop_sound(void) {
    uint8_t tmp = inb(0x61) & 0xFC;
    outb(0x61, tmp);
    sound_off_tick = 0;
}

void beep(uint32_t frequency, uint64_t duration_ticks) {
    play_sound(frequency);
    sleep_ticks(duration_ticks);
    stop_sound();
}

// 割り込みやRing 3から呼んでも即座に鳴り始め、タイマー割り込みが自動で止めてくれる
void request_beep(uint32_t frequency, uint64_t duration_ticks) {
    play_sound(frequency);
    sound_off_tick = ticks + duration_ticks;
}

void process_beep_request(void) {
    // タイマー割り込み連動になったため処理不要（互換用に残す）
}

// 100Hzタイマー割り込みごとに呼ばれ、期限が来たら自動で音を止める
void sound_timer_tick(void) {
    if (sound_off_tick != 0 && ticks >= sound_off_tick) {
        stop_sound();
    }
}
