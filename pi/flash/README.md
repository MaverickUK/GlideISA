# Loading the card's firmware from the Pi

The Pi sits on the card and is wired to the RP2354B's programming pins, so it can load new firmware without opening the PC. Over Wi-Fi, for example.
**Not yet tried on a real card.** Tested: the script's every ending, with a stand-in for the programmer; the settings, with the real programmer; no answer from the chip. Not tested: an actual load.

    cd pi/flash
    sudo ./flash_card.sh --setup      # once: builds the programmer. Perhaps 20 minutes on a Zero 2 W
    sudo ./flash_card.sh --check      # does the chip answer?
    sudo ./flash_card.sh              # load prebuilt/glide_isa.uf2

Quit any 3D game on the PC first. The script stops `glide_pi`, loads and checks the firmware, restarts the chip, and starts `glide_pi` again.
For the very first load use USB ([firmware/README.md](../../firmware/README.md)): it shows that the card works before a Pi goes on it. USB also always works if a load goes wrong.

## Why it has its own programmer and pin settings
- The OpenOCD in Raspberry Pi OS may be too old for this chip: release 0.12 does not know the RP2350. `--setup` builds Raspberry Pi's own version, fixed to one commit, in `/opt/glide-openocd`.
- OpenOCD's standard Raspberry Pi settings use GPIO 8 to 11. On this card those are data lines, and the card may be driving them. `swd.cfg` uses only GPIO22 (clock) and GPIO23 (data).
- GPIO4 is the chip's reset. The script pulls it low or lets it go, and never drives it high.

`pi/tests/test_flash.sh` runs the tests.
