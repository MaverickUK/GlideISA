#!/usr/bin/env python3
"""tour.py HOST [SECONDS]: shows the Pi's picture settings one after the other while a game runs, some seconds each.
It waits until the game has drawn for a while, and puts everything back at the end. Needs glide_pi --card --web 8080."""
import json, os, signal, sys, time, urllib.request
host, each = sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 6
shots = os.environ.get("SHOTS")                        # a folder: also saves a small picture of each, for tests
TOUR = [("Nothing added", {}), ("Statistics on (on the monitor only)", {"STATS": 2}),
    ("Antialiasing: FXAA", {"AA": 1}), ("Antialiasing: 4x multisample", {"AA": 2}), ("Antialiasing: T-Buffer", {"AA": 3}), ("Drawn at twice the size", {"SCALE": 1}),
    ("Texture filter: pixels", {"FILTER": 1}), ("Sharper textures", {"SHARP": 3}), ("Like a Voodoo: 16-bit, dithered, filtered", {"COLOR": 1, "DITHER": 1, "OUTFILTER": 1}),
    ("Digital vibrance", {"VIBRANCE": 3}), ("Depth of field", {"DOF": 3}), ("Bloom", {"BLOOM": 3}), ("Motion blur", {"BLUR": 3}),
    ("Bump mapping", {"BUMP": 3}), ("Detail textures", {"DETAIL": 3}), ("Ambient occlusion", {"AO": 3}), ("Frame generation (slow)", {"BETWEEN": 1}),
    ("Cel shading", {"STYLE": 4}), ("Black and white", {"STYLE": 1}), ("Green monitor", {"STYLE": 2}), ("Amber monitor", {"STYLE": 3}),
    ("VGA, 256 colours", {"STYLE": 5}), ("EGA, 16 colours", {"STYLE": 6}), ("CGA, 4 colours", {"STYLE": 7})]
def ask(path, post=False):
    r = urllib.request.Request(f"http://{host}:8080/{path}", method="POST" if post else "GET", headers={"X-Glide": "1"})
    return urllib.request.urlopen(r, timeout=4).read()
def put(name, v): ask(f"set/{name}/{v}", True)
def state(): return json.loads(ask("state"))
def main():
    print("Tour: waiting for the game's 3D to start...", flush=True); quiet = 0
    while quiet < 6: quiet = quiet + 1 if state()["playing"] else 0; time.sleep(1)
    start = {i["name"]: i["value"] for i in state()["items"]}; on = {}
    try:
        for k, (title, want) in enumerate(TOUR):
            for n in on: put(n, start[n])
            for n, v in want.items(): put(n, v)
            on = {n: v for n, v in want.items() if n != "STATS"}; time.sleep(each * .6)
            if shots: open(f"{shots}/{k:02d}.bmp", "wb").write(ask("picture"))
            time.sleep(each * .4); s = state()
            print(f"Tour {k + 1:2d}/{len(TOUR)}: {title:45s}{s['fps']:5.1f} frames/s" + ("" if s["playing"] else "   (the game is not drawing)"), flush=True)
    finally:
        ask("set/GAME/1", True); print("Tour: the end. The game's own settings are back", flush=True)
def stop(*_): raise KeyboardInterrupt
signal.signal(signal.SIGTERM, stop)               # play.sh does this when the game ends
try: main()
except KeyboardInterrupt: pass
except OSError as e: print(f"Tour: no answer from {host}:8080 ({e}). glide_pi needs --web 8080", flush=True)
