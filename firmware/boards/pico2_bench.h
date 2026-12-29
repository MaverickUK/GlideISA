// A Raspberry Pi Pico 2 for the test programs in bench/.
#ifndef _BOARDS_PICO2_BENCH_H
#define _BOARDS_PICO2_BENCH_H
// pico_cmake_set PICO_PLATFORM=rp2350
#define PICO_RP2350A 0                 // it is an A, but the card's firmware is built for the B. Pins above 29 are never relied on
#define PICO_DEFAULT_LED_PIN 25
#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1
#define PICO_FLASH_SPI_CLKDIV 2
// pico_cmake_set_default PICO_FLASH_SIZE_BYTES = (4 * 1024 * 1024)
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (4 * 1024 * 1024)
#endif
#define PICO_RP2350_A2_SUPPORTED 1
#endif
