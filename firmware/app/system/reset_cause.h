#ifndef RESET_CAUSE_MERLIN_H
#define RESET_CAUSE_MERLIN_H


/* GET_VERSION reset_cause bitmap, protocol.md §12.2 */
#define RESET_CAUSE_POR      (1U << 0)  /* power-on / brown-out (PORRSTF)  */
#define RESET_CAUSE_PIN      (1U << 1)  /* NRST pin (PINRSTF)              */
#define RESET_CAUSE_SOFTWARE (1U << 2)  /* NVIC_SystemReset (SFTRSTF)      */
#define RESET_CAUSE_IWDG     (1U << 3)  /* independent watchdog (IWDGRSTF) */
#define RESET_CAUSE_WWDG     (1U << 4)  /* window watchdog (WWDGRSTF)      */
#define RESET_CAUSE_LOWPOWER (1U << 5)  /* low-power reset (LPWRRSTF)      */
#define RESET_CAUSE_OBL      (1U << 6)  /* option byte load (OBLRSTF)      */

#include <stdint.h>
void reset_cause_init(void);
uint8_t reset_cause_get(void);

#endif
