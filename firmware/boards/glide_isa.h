// Board definition: Glide ISA card rev A (RP2354B, 2 MB flash in package)
#ifndef _BOARDS_GLIDE_ISA_H
#define _BOARDS_GLIDE_ISA_H
// pico_cmake_set PICO_PLATFORM=rp2350
#define GLIDE_ISA_REV_A
#define PICO_RP2350A 0                 // 48-GPIO part
#define PICO_DEFAULT_LED_PIN 46
#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1
#define PICO_FLASH_SPI_CLKDIV 2
// pico_cmake_set_default PICO_FLASH_SIZE_BYTES = (2 * 1024 * 1024)
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (2 * 1024 * 1024)
#endif
// Y1 is a low-cost crystal, so allow it extra time to start
#define PICO_XOSC_STARTUP_DELAY_MULTIPLIER 64
#endif
