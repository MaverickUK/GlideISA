#!/usr/bin/env python3
"""tomb.py FILES: makes build/games/TOMB, a Tomb Raider for our card with two levels, from the free 1996 demos.

FILES is a folder with these three. None of them is ours to pass on:
  tombdemo.zip, tombdem2.zip   https://archive.org/details/TombRaiderDemo
  tumbrush.exe                 the Voodoo Rush patch of 1 June 1997, https://philscomputerlab.com/tomb-raider.html (CRC-32 5A17B7F3)
The patch is for the full game. So the first demo's levels are put into the full game's order, and the pictures and films the demos lack are blank.
"""
import os, struct, sys, zipfile, zlib

def convert(d):
    """The first demo keeps the palette before the cameras, the full game after the light map. Everything before it must be walked through."""
    o = 0
    def u(f):
        nonlocal o; v = struct.unpack_from('<' + f, d, o)[0]; o += struct.calcsize('<' + f); return v
    def skip(size, f='I'):
        nonlocal o; n = u(f); o += n * size; return n
    assert u('I') == 32, 'not a Tomb Raider 1 level'
    skip(65536); u('I')                                      # texture pages
    for _ in range(u('H')):                                  # rooms
        o += 16; skip(2); skip(32, 'H'); o += struct.unpack_from('<H', d, o)[0] * struct.unpack_from('<H', d, o + 2)[0] * 8 + 4; o += 2; skip(18, 'H'); skip(18, 'H'); o += 4
    for size in 2, 2, 4, 32, 6, 8, 2, 4, 2, 18, 32, 20, 16, 8: skip(size)      # floor, meshes, their places, animations, states, dispatches, commands, trees, frames, models, statics, textures, sprites, their lists
    palette = o; o += 768
    skip(16); skip(16); boxes = skip(20); skip(2); o += boxes * 12; skip(2); skip(22); o += 8192      # cameras, sounds, boxes, overlaps, zones, moving textures, things, light map
    light = o; skip(16, 'H'); skip(1, 'H'); o += 512; skip(8); skip(1); skip(4)
    assert o == len(d), 'the level is not in the demo\'s order'
    return d[:palette] + d[palette + 768:light] + d[palette:palette + 768] + d[light:]

def picture():
    """A black PCX, 640 x 480."""
    return struct.pack('<BBBBHHHHHH', 10, 5, 1, 8, 0, 0, 639, 479, 640, 480) + bytes(48) + b'\0\1' + struct.pack('<HH', 640, 1) + bytes(58) + (b'\xff\0' * 10 + b'\xca\0') * 480 + b'\x0c' + bytes(768)

def film(frames=4):
    """An Eidos RPL in which every frame says "as before". The game's player takes video format 124 only."""
    video, sound, start = struct.pack('<II', 0, 32) + bytes(24), bytes(22050 // 15), 512
    at = [start + i * (len(video) + len(sound)) for i in range(frames + 1)]
    head = ['ARMovie', 'Blank', 'None', 'Glide ISA', '124 video format', '320 pixels', '240 pixels', '16 bits per pixel', '15.0 frames per second', '101 sound format', '22050 Hz', '1 channel', '8 bits per sample (UNSIGNED)',
            '1 frame per chunk', '%d number of chunks' % (frames - 1), '%d even chunk size' % len(video), '%d odd chunk size' % len(video), '%d offset to chunk cat' % at[-1], '0 offset to sprite', '0 size of sprite', '0 offset to key frames']
    return ('\n'.join(head) + '\n').encode().ljust(start, b'\0') + (video + sound) * frames + ''.join('%d , %d ; %d\n' % (a, len(video), len(sound)) for a in at[:-1]).encode()

SOUND = """
[DIGITAL]
DeviceName  = Sound Blaster 16/AWE32
DeviceIRQ   = 7
DeviceDMA   = 1
DevicePort  = 0x220
DeviceID    = 0xe016

[MIDI]
DeviceName  = No MIDI Device
DevicePort  = 0xffffffff
DeviceID    = 0xffffffff
"""

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    here = os.path.dirname(os.path.abspath(__file__)); to = here + '/build/games/TOMB'; a, b = (zipfile.ZipFile(os.path.join(sys.argv[1], n)) for n in ('tombdemo.zip', 'tombdem2.zip'))
    patch = open(os.path.join(sys.argv[1], 'tumbrush.exe'), 'rb').read()
    if zlib.crc32(patch) != 0x5A17B7F3: sys.exit('tumbrush.exe is not the patch of 1 June 1997')
    os.makedirs(to + '/DATA', exist_ok=True); os.makedirs(to + '/FMV', exist_ok=True)
    out = {'TOMB.EXE': patch, 'GLIDE2X.OVL': open(here + '/../../prebuilt/GLIDE2X.OVL', 'rb').read(), 'HMISET.CFG': SOUND.replace('\n', '\r\n').encode(),
           'DATA/TITLE.PHD': convert(a.read('tombraid/DATA/TITLE.PHD')), 
           # The title screen plays a demo by itself on level 2, and that stops with "GetHeight(): Unknown type" on the smaller of the two levels. So that one comes first
           'DATA/LEVEL1.PHD': b.read('trdemo/DATA/LEVEL2.PHD'), 'DATA/LEVEL2.PHD': convert(a.read('tombraid/DATA/LEVEL2.PHD')), 'DATA/TITLEH.PCX': a.read('tombraid/DATA/TITLEH.PCX'), 'DATA/INSTALL.PCX': a.read('tombraid/DATA/INSTALL.PCX')}
    for n in 'DOS4GW.EXE', 'HMIDET.386', 'HMIDRV.386', 'SETTINGS.DAT', 'SETUP.EXE': out[n] = a.read('tombraid/' + n)
    for n in 'EIDOSPC', 'END', 'CRED1', 'CRED2', 'CRED3': out['DATA/%s.PCX' % n] = picture()
    for n in 'CAFE MANSION SNOW LIFT VISION CANYON PYRAMID PRISON END CORE ESCAPE'.split(): out['FMV/%s.RPL' % n] = film()
    for n in os.listdir(to):                                 # the patch keeps each level's textures in files, and does not notice when the level is another one
        if n.startswith('LEV') and n.endswith('.3DF'): os.remove(to + '/' + n)
    for n, d in out.items(): open(to + '/' + n, 'wb').write(d)
    print('made', os.path.relpath(to))
main()
