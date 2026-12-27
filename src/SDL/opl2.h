#ifndef REVENGE_SDL_OPL2_H
#define REVENGE_SDL_OPL2_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Audio state belongs to the mixer. Call under the audio mutex or while
 * the stream is closed. The address and data ports have separate writes. */
void OPL2Write(uint16_t port, uint8_t value);
int32_t OPL2Sample(void);
void OPL2Close(void);
const char *OPL2License(void);

#ifdef __cplusplus
}
#endif

#endif
