# Notes for Claude (and anyone else picking this up)

Peter Bridger's home-made 3dfx-style ISA card. Read `docs/status.md` and `docs/decisions.md` before changing anything.

## The one rule that shapes everything
**The ISA bus is the bottleneck (3-4 MB/s).** Spend processor time on the PC and GPU time on the Pi to save bytes.

## Contracts between the parts
Change both sides together, and their tests.
- `pi/src/glide_stream.h`: the command stream, shared by the DOS driver and the Pi. C89, no dependencies.
- `GLIDEISA.CFG`: read by `driver/dos/src/setup.c`, written by `settings/common/model.c`.
- `firmware/src/regs.h`: the card's ports, used by the firmware and the driver. The rules are in `firmware/README.md`.
- `firmware/src/pins.h`: must match the board. `check_pins.py` compares them.

## Tests: run the ones for what you touched
| Part | From its folder |
|---|---|
| DOS driver | `make test`, `make WATCOM=... test-ovl` |
| Windows driver (shares `driver/dos/src`: run both) | `make WATCOM=... test`, or `test-direct` where Wine cannot reach ports (an emulated x86) |
| `driver/opengl` | `make test`; build and run `games/quake`, and `driver/windows` |
| `driver/direct3d` | `driver/windows`, then `driver/windows/tests/d3dcompare.sh` |
| Pi | `make test` |
| `settings` (shares `driver/dos/src/setup.c`'s names and `glide_stream.h`) | `make WATCOM=... test` |
| Anything that changes the picture | Compare with a software Voodoo: `docs/compatibility.md`, `tools/compare` |
| Firmware | the four commands at the end of `firmware/README.md` |
| Board | `cd hardware/checks && python3 verify.py`, then KiCad's own DRC |

## Conventions
- The Glide driver may not call the C library, use `malloc`, or rely on start-up code. Watcom warnings are errors.
- A new driver call must keep the exported names exactly equal to `driver/dos/tests/exports.txt`.
- When a game is tested, in simulation or on the card, update its row in the README's "Games tested" table.
- **Before any board order, do every step in `hardware/checks/README.md`, and tell Peter directly about anything not done. A line in a status file is not enough.**
- A change that makes something faster, or an idea that did not, gets a row in `docs/performance.md`, with how it was measured.
- Say plainly what has only been simulated. Update `docs/status.md` when something runs on real hardware.
- Board changes after rev A's order mean a new revision; keep the ordered files as they are.
- Do not copy code from 3dfx's released Glide source or from Glidulator (GPL): read them for behaviour only.
