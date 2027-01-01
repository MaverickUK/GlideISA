#pragma once
#include <stdint.h>
#include <stdio.h>
#include "hw.h"
typedef struct { int present, no_pi, stuck, old_card, no_answer, answers; uint32_t speed, late, clock;       /* late: seconds in which the Pi does nothing. clock: reads a second, 0 = 2000 */
     uint64_t writes, dwords; FILE *record; char log[200]; const char *name; } host_t;
extern host_t host;
