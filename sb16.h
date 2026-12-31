#ifndef SB16_H
#define SB16_H

#include <stdint.h>

int sb16_init(void);
int sb16_is_available(void);
void sb16_play_pcm(const uint8_t *samples, uint16_t length, uint16_t sample_rate);
void sb16_play_chime(void);
void sb16_play_laser(void);

#endif
