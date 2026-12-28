// GPIO map for rev A. Must match the KiCad netlist (tests/check_pins.py checks it).
#pragma once
#define PIN_D_BASE    0   // GPIO0-7 = D8-D15, GPIO8-15 = D0-D7 (bytes swapped)
#define PIN_SA_BASE  16   // SA0-SA4
#define PIN_IOR_N    21
#define PIN_IOW_N    22
#define PIN_RESET    23   // active high
#define PIN_SEL_N    24
#define PIN_WAIT     25   // high = pull IOCHRDY low
#define PIN_PI_DREQ  29
#define PIN_PI_SYNC  30
#define PIN_PI_READY 31
#define PIN_PI_D_BASE 32
#define PIN_PI_SOE_N 40
#define PIN_PI_SWE_N 41
#define PIN_PI_DACK  42
#define PIN_LED      46
