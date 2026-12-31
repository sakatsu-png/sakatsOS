#ifndef SOUND_H
#define SOUND_H

#include <stdint.h>

void sleep_ticks(uint64_t wait_ticks);
void play_sound(uint32_t frequency);
void stop_sound(void);
void beep(uint32_t frequency, uint64_t duration_ticks);
void request_beep(uint32_t frequency, uint64_t duration_ticks);
void process_beep_request(void);
void sound_timer_tick(void);

#endif
