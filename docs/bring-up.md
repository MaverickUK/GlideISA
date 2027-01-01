# First power-up, in order

Stop at the first step that fails. Use a PC you can afford to lose.

1. **Pi alone, no card.** Run `pi/install/setup.sh`, then `pi/install/first_run.sh` ([before the card arrives](before-the-card.md)). Do this before soldering the header.
   Link speed should be well above 4 MB/s.
   With a Pico 2, also try the [self-test and the link test](../firmware/bench/README.md): they show firmware or link faults without a card in the way.
2. **Bare card, no Pi, no PC.** Check for shorts from 5 V and from 3.3 V to GND. Power it from a bench supply at 5 V with a current limit.
   Expect 3.3 V, and about 1.1 V at C10.
3. **Load the firmware** over USB on J4 or SWD on J3 ([firmware/README.md](../firmware/README.md)). The LED blinks slowly.
4. **In the PC, still no Pi.** Run `ISATEST`. It checks the ID, every data line and two seconds of data, and shows the speed.
   No card found? Another card may be at 0x300 (network and XT-IDE cards often are): move the jumper.
5. **Fit the Pi** after `pi/install/setup.sh --card`, which starts `glide_pi` with it. The LED stays on when the Pi is ready.
   Never power the Pi from its own USB socket while it is on the card.
6. **DOS driver.** Copy `GLIDE2X.OVL` over the one in a game's folder (keep the original), add a `GLIDEISA.CFG` with `LOG=1`, and start the game.
   `GLIDEISA.LOG` says what went wrong, or the frame rate and bytes per frame.
   Once that works, run our DOS Quake with `SHAPES=ON` as well: [much faster without the card](status.md#the-night-to-1-january-2027-what-the-pi-remembers), and off by default only because the card has not run it yet.
7. **New firmware later on:** the Pi can load it, without opening the PC: [pi/flash](../pi/flash/README.md). Try `--check` first.
8. **Something drawn wrongly?** On the Pi, `glide_pi --record bad.gs`, then `glide_pi --play bad.gs` anywhere to see it again.
