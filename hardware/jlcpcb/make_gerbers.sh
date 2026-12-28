#!/bin/sh
# Run here, with KiCad 7 installed: rebuilds the three files JLCPCB needs from ../kicad.
set -e; cd "$(dirname "$0")"; T=$(mktemp -d)
kicad-cli pcb export gerbers --no-x2 -l F.Cu,B.Cu,F.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts -o "$T/" ../kicad/GlideISA.kicad_pcb
kicad-cli pcb export drill --format excellon --excellon-separate-th -o "$T/" ../kicad/GlideISA.kicad_pcb
(cd "$T" && zip -q g.zip *) && mv "$T/g.zip" GlideISA_gerbers.zip
python3 make_bom_cpl.py
