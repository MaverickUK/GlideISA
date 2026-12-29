# Switch test board
The VGA switch from rev B on its own, to try the MS9292 converter with real monitors before rev B is ordered. **Schematic only: no board layout yet.**

Any HDMI source goes in J6's place (a full-size HDMI A socket). J1 is 5 V in. J2 brings out the picture select, reset and data lines.
Try it with CRTs and LCDs: 640x480 at 60 Hz, 75 Hz and 800x600 at 60 Hz; sync polarity (JP5, JP6); and with the monitor's ID lines joined or not (JP7, JP8).

Electrical rules: 0 errors, 5 notes about the 74HC86 symbol ([report](erc.rpt)). Netlist against the intended circuit: 258 pins, 0 differences.
