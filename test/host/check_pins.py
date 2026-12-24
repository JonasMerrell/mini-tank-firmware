#!/usr/bin/env python3
"""Compare the pins in src/config.h with the two perfboard layouts: python3 test/host/check_pins.py"""
import os, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); FW = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(FW, '..', 'perfboard')); sys.dont_write_bytecode = True
import layout, layout_devkit
NAMES = 'L_IN1 L_IN2 R_IN1 R_IN2 STBY LED ARM_STICK ARM_BUCKET ARM_BOOM ARM_SWING'.split()
SRC = '#include <cstdio>\n#include "config.h"\nint main(){' + ''.join(f'printf("%d ",PIN_{n});' for n in NAMES) + '}'

def config(*flags):
    with tempfile.TemporaryDirectory() as d:
        subprocess.run(['g++', '-std=c++17', '-I', HERE, '-I', FW + '/src', *flags, '-x', 'c++', '-', '-o', d + '/p'], input=SRC, text=True, check=True)
        return dict(zip(NAMES, map(int, subprocess.check_output([d + '/p'], text=True).split())))

def wired(m, chip):
    gpio = lambda net: int(next(p for p in m.N[net] if p.startswith(chip)).split()[-1].removeprefix('IO'))
    end = lambda net: next(p for p in m.N[net] if p.startswith('Motors')).split()[-1]
    w = {'STBY': gpio('STBY')}
    for ch in 'AB':
        side = end(ch + 'O1')[0]
        # OUT1 must be the motor's + on both boards, or forward turns into backward
        assert (end(ch + 'O1'), end(ch + 'O2')) == (side + '1', side + '2'), (chip, ch, 'motor polarity')
        w[side + '_IN1'], w[side + '_IN2'] = gpio(ch + 'IN1'), gpio(ch + 'IN2')
    for n, (g, _) in zip(('ARM_STICK', 'ARM_BUCKET', 'ARM_BOOM', 'ARM_SWING'), m.SG): w[n] = int(g)  # left to right
    return w

for name, m, chip, flags in (('c3', layout, 'ESP32-C3', ()), ('devkit', layout_devkit, 'ESP32', ('-DCONFIG_IDF_TARGET_ESP32=1',))):
    m.check(); c, w = config(*flags), wired(m, chip)
    bad = {k: (c[k], v) for k, v in w.items() if c[k] != v}
    assert not bad, (name, 'pin: (config.h, layout)', bad)
    assert len(set(c.values())) == len(c), (name, 'pin used twice', c)
    print(name, 'pins match:', c)
