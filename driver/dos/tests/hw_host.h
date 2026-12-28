#pragma once
#include <stdint.h>
#include <stdio.h>
#include "hw.h"
typedef struct { int present, no_pi, stuck; uint32_t speed; uint64_t writes, dwords; FILE *record; char log[200]; } host_t;
extern host_t host;
