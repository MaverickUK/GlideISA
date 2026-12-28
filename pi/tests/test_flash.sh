#!/bin/bash
# Runs flash_card.sh with a stand-in for the programmer, and looks at what it does with the pins and says.
cd "$(dirname "$0")/.." || exit 1; t=$(mktemp -d); trap 'rm -rf "$t"' EXIT; mkdir -p "$t/ocd/bin"; bad=0
cat > "$t/ocd/bin/openocd" <<'S'
#!/bin/bash
n=$(cat "$STUB/n" 2>/dev/null || echo 0); echo $((n + 1)) > "$STUB/n"; echo "ocd $*" >> "$STUB/pins"
for a in "$@"; do case $a in "program "*) set -- $a; cp "$2" "$STUB/got.bin"; echo "** Programming Started **";; esac; done
case $MODE in good) echo "** Verified OK **"; exit 0;; second) [ "$n" = 1 ] && { echo "** Verified OK **"; exit 0; }; echo "Error: no reply"; exit 1;;
    lies) exit 0;; *) echo "Error: no reply"; exit 1;; esac
S
chmod +x "$t/ocd/bin/openocd"; export STUB=$t GLIDE_OPENOCD=$t/ocd GLIDE_TEST=$t/pins
go() { local want=$1 text=$2; export MODE=$3; shift 3; rm -f "$t/n" "$t/pins" "$t/got.bin"; out=$(flash/flash_card.sh "$@" 2>&1 < "$t/in"); rc=$?
    if [ "$rc" = "$want" ] && grep -q "$text" <<< "$out"; then echo "ok   $text"; else echo "FAIL want $want '$text', got $rc: $out"; bad=1; fi
    if [ -f "$t/pins" ] && [ "$(grep '^pin' "$t/pins" | tail -1)" != "pin 4 ip pn" ]; then echo "FAIL the chip was left in reset"; bad=1; fi
    if grep -q "^pin" "$t/pins" 2>/dev/null && grep "^pin" "$t/pins" | grep -vqE "^pin 4 (op dl|ip pn)$"; then echo "FAIL touched another pin"; bad=1; fi; }
echo y > "$t/in"; go 0 "Firmware loaded and checked" good; python3 flash/uf2bin.py ../prebuilt/glide_isa.uf2 "$t/want.bin" > /dev/null; cmp "$t/got.bin" "$t/want.bin" || bad=1
go 0 "Firmware loaded and checked" second -y; go 1 "stopped part-way" dead -y; go 1 "stopped part-way" lies -y; go 0 "The chip answers" good -y --check; go 1 "does not answer" dead -y --check
echo n > "$t/in"; go 1 "Nothing done" good; [ ! -f "$t/n" ] || { echo "FAIL went on after no"; bad=1; }
: > "$t/in"; go 1 "Nothing done" good
go 1 "not found" good -y "$t/none.uf2"; head -c 30000 ../prebuilt/glide_isa.uf2 > "$t/short.uf2"; go 1 "not a whole UF2" good -y "$t/short.uf2"
head -c 10240 ../prebuilt/glide_isa.uf2 > "$t/cut.uf2"; go 1 "blocks of" good -y "$t/cut.uf2"; [ ! -f "$t/n" ] || { echo "FAIL flashed half a file"; bad=1; }
GLIDE_OPENOCD=$t/none go 1 "programmer is not there" good -y
[ $bad = 0 ] && echo "flash: ok" || { echo "flash: FAILED"; exit 1; }
