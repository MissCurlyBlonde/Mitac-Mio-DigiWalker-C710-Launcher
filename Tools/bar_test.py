"""bar_test.py - PC test of the seconds bar (the "BAR PURE" block of C710auto.c). Run:  cd tools ; python3 bar_test.py [folder for pictures]
Extracts the block, compiles it with gcc and checks (v19, round corners): the pixel list has every ring pixel once and no gaps, straight
pieces equal v18, 15 s per quarter clockwise, the fast incremental repaint gives exactly the same pixels as a full repaint, the
screen corners stay untouched. With a folder name it also writes zoomed pictures of the corners. Needs gcc. Prints ALL TESTS PASSED. (v18, v19)"""
import os, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__))
from launcher_source import read_launcher
src = read_launcher(os.path.join(here, '..', 'C710auto.c'), encoding='latin-1')
a = src.index('/* ==== BAR PURE BEGIN ==== */'); b = src.index('/* ==== BAR PURE END ==== */')
head = '''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef unsigned short WORD; typedef uint32_t DWORD;
#define SCR_W 320
#define SCR_H 240
'''
d = tempfile.mkdtemp()
open(os.path.join(d, 'pure.h'), 'w').write(head + src[a:b])
open(os.path.join(d, 't.c'), 'w').write(open(os.path.join(here, 'bar_test.c')).read())
r = subprocess.run(['gcc', '-O1', '-Wno-unused-function', '-Wno-misleading-indentation', '-o', os.path.join(d, 't'), os.path.join(d, 't.c'), '-lm'], capture_output=True, text=True)
if r.returncode:
    print(r.stderr); sys.exit(1)
sys.exit(subprocess.run([os.path.join(d, 't')] + sys.argv[1:]).returncode)
