#!/usr/bin/env python3
"""The first test disk for the real card, for WAITER.EXE: the bus first, then Quake.
Usage: card_disk.py DISK.IMG ISATEST.COM GLIDE2X.OVL QGLIDE.EXE WAITER.EXE DOS4GW.EXE [NAME]     Needs mtools. NAME is the first line of JOB.TXT.
Quake's own files must be on the PC already, in C:\\GLIDEISA\\ID1. The report is PCSPEED.TXT on the disk.
It stops at the first thing that fails, and nothing in it waits for a key or for ever."""
import os, subprocess, sys, tempfile

def quake(demo, shapes):
    return '\n'.join(['ECHO SHAPES=%s>GLIDEISA.CFG' % shapes, 'ECHO LOG=1>>GLIDEISA.CFG', 'IF EXIST QUAKE.LOG DEL QUAKE.LOG', 'IF EXIST GLIDEISA.LOG DEL GLIDEISA.LOG',
        'ECHO === %s, SHAPES=%s >> A:\\PCSPEED.TXT' % (demo, shapes), 'CARDQ.EXE -frames 20000 +timedemo %s > OUT.TXT' % demo,
        'IF NOT EXIST GLIDEISA.LOG GOTO NOLOG', 'TYPE QUAKE.LOG >> A:\\PCSPEED.TXT', 'TYPE GLIDEISA.LOG >> A:\\PCSPEED.TXT'])

def job():
    at = ['300', '320', '340', '240']; t = ['@ECHO OFF', 'C:', 'CD C:\\GLIDEISA', 'ECHO Glide ISA, first disk with the card > A:\\PCSPEED.TXT',
         'IF NOT EXIST A:\\ISATEST.COM GOTO NOTEST']       # a program that is missing leaves ERRORLEVEL as it was, which would look like a pass
    for a in at:                                                 # a wrong address is only read from, never written to
        t += ['A:\\ISATEST.COM %s >> A:\\PCSPEED.TXT' % a, 'IF NOT ERRORLEVEL 1 GOTO AT%s' % a]
    t += ['ECHO STOPPED: no address passed >> A:\\PCSPEED.TXT', 'GOTO END']
    for a in at:
        t += [':AT' + a] + ['A:\\ISATEST.COM %s >> A:\\PCSPEED.TXT' % a, 'IF ERRORLEVEL 1 GOTO UNSURE'] * 4 + ['GOTO QUAKE']
    t += [':UNSURE', 'ECHO STOPPED: the bus test passed once and then failed >> A:\\PCSPEED.TXT', 'GOTO END', ':QUAKE', 'COPY A:\\*.EXE', 'COPY A:\\GLIDE2X.OVL',
          quake('demo1', 'OFF'), quake('demo1', 'ON'), quake('demo2', 'ON'), quake('demo3', 'ON'), 'ECHO ALL DONE >> A:\\PCSPEED.TXT', 'GOTO END',
          ':NOTEST', 'ECHO STOPPED: ISATEST.COM is not on the disk >> A:\\PCSPEED.TXT', 'GOTO END',
          ':NOLOG', 'ECHO STOPPED: the driver left no log >> A:\\PCSPEED.TXT', 'TYPE OUT.TXT >> A:\\PCSPEED.TXT', ':END', 'A:', '']
    return '\n'.join(t).replace('\n', '\r\n').encode()

if __name__ == '__main__':
    if len(sys.argv) not in (7, 8): sys.exit(__doc__)
    img, files = sys.argv[1], dict(zip(['ISATEST.COM', 'GLIDE2X.OVL', 'CARDQ.EXE', 'WAITER.EXE', 'DOS4GW.EXE'], sys.argv[2:7]))
    with tempfile.TemporaryDirectory() as d:
        for n, text in (('JOB.BAT', job()), ('JOB.TXT', (sys.argv[7] if len(sys.argv) > 7 else 'card 1').encode() + b'\r\n')):
            open(os.path.join(d, n), 'wb').write(text); files[n] = os.path.join(d, n)
        if os.path.exists(img): os.remove(img)
        subprocess.check_call(['mformat', '-C', '-f', '1440', '-i', img, '::'])
        for n, f in files.items(): subprocess.check_call(['mcopy', '-i', img, f, '::' + n])
