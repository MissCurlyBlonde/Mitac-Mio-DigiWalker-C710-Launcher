#!/usr/bin/env python3
"""
c710_structure.py - adds a table of contents and numbered SECTION labels to C710auto.c, and writes PROJECT_MAP.txt.

It inserts COMMENTS ONLY, at safe places (never inside a function or a comment), and then proves it: the program text
with all comments removed must be identical before and after.  Nothing is moved, nothing is deleted.

    python c710_structure.py  C710auto.c  C710auto_structured.c  PROJECT_MAP.txt
"""
import re
import sys
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c710_verify import strip_code

VERSION = 'v25 (structured, 7 Dec 2026)'

# (anchor, title, what it does)   anchor = ('func', name, nth definition) or ('text', regex)
SECTIONS = [
 (('func', 'ro_fix', 1), 'ROMANIAN TEXT, FONTS AND SMALL HELPERS',
  'Romanian letters in Tahoma (ro_fix), day/month names, fonts, byte readers, lerp, the debug log (log_line -> launcher_log.txt).'),
 (('func', 'blur_h', 1), 'PICTURE TOOLS',
  'Blur, LZ4 unpacking, RGB555 packing, box average, backdrops, glass tiles, and the c7m2 patch decoder used by the PC mirror.'),
 (('text', r'file themes \(v15\): reading'), 'FILE THEME PARSING (theme.txt, v1 theme files)',
  'Pure functions that read theme.txt (colours, flags, sound names), the themes.txt list, and blend a tile picture over the screen.'),
 (('text', r'BAR PURE BEGIN'), 'SECONDS BAR (the ring along the 4 edges of the screen)',
  'Geometry and pixel painting of the clock\'s seconds bar: 15 s per edge, clockwise, anti-aliased tip, integer maths only.'),
 (('func', 'dib16_only', 1), 'DRAWING PRIMITIVES',
  'Bitmaps (make_dib16), boxes, text with shadow, rounded rectangles, ellipses, polygons, gradients: everything else draws with these.'),
 (('func', 'icon_photo', 1), 'TILE ICONS (vector glyphs)',
  'The small icons drawn by code for the built-in tiles (photo, clock, calendar, folder, music, monitor, power, restart...).'),
 (('func', 'parse_num', 1), 'SAVED SETTINGS AND launcher.txt',
  'Reading/writing small text files on the card (positions, clock choice, theme), load_saved, add_tile and load_config (launcher.txt).'),
 (('func', 'file_exists', 1), 'FINDING PROGRAMS AND BUILDING THE TILE LIST',
  'find_prog/find_any look for programs on the card; build_tiles makes the tile list; tiles.txt keeps the order.'),
 (('func', 'tile_rect', 1), 'TILE GRID, PAGES, TOUCH HIT TEST',
  'Where each tile sits (4 x 3 grid), pages, which tile was touched. Contains DEAD carousel code (car_*), to be removed.'),
 (('func', 'protected_name', 1), 'RUNNING PROGRAMS AND THE PC SYNC PROGRAM',
  'Lists and closes running programs (never the protected ones), starts/stops the ActiveSync helper process.'),
 (('func', 'get_key_fn', 1), 'HARDWARE KEYS',
  'Reads the device keys through GetAsyncKeyState (hardware Home key) and runs the key timer.'),
 (('func', 'go_home', 1), 'HOME BUTTON, TASKBAR, DESKTOP, STARTING PROGRAMS',
  'The draggable home button, going back to the launcher, showing the taskbar/desktop, starting a program.'),
 (('func', 'free_image', 1), 'PC SCREEN (Display) AND PHOTO FRAME: BUFFERS AND PICTURES',
  'Canvas and patches of the Display/Mirror function, keyframe requests, photo frame scanning and picture loading (BMP, imgdecmp attempt).'),
 (('func', 'reg_default', 1), 'FILE ASSOCIATIONS, VIDEO LIST AND PLAYER',
  'Registers file types, command line, finds videos, picks the player, launches it, draws the video list.'),
 (('func', 'khist_add', 1), 'KEY TESTER SCREEN',
  'The screen that shows which hardware key was pressed (history list).'),
 (('func', 'theme_row_at', 1), 'THEMES LIST, SETTINGS TILE, TILE ORDER FILE, TOASTS',
  'The Themes screen rows, the Settings tile (names on/off, tile order), tiles.txt saving, the file browser and the small pop-up messages.'),
 (('func', 'keeps_awake', 1), 'SCREEN MODES, SET TIME, SUSPEND / RESTART, TILE ACTIONS',
  'set_mode (which screen is shown), dimming, the manual Set Time screen, suspend and restart, what each tile does (do_tile).'),
 (('func', 'make_background', 1), 'BACKGROUND PICTURES',
  'Gradient background, menu_bg.bmp / clock_bg.bmp loading, the blurred glass base used by the built-in themes.'),
 (('func', 'v2_sync_leds', 1), 'THEME FILE SYSTEM v2 (PNG themes) AND LEDS',
  'Reads PNG pictures straight from the theme folder: screens, tile plate/icon/press layers, weather 56 px, jewel animation, image sequences, active theme, LEDs.'),
 (('func', 'ft_path', 1), 'FILE THEMES v1 (.c7i / .c7t made by the builder)',
  'The older theme loader: backgrounds, tile pictures, sounds, theme list, colours. Kept working for the old themes.'),
 (('func', 'draw_bg', 1), 'BACKGROUND DRAWING AND THE STATUS JEWEL (link light)',
  'draw_bg picks the right background; the jewel at the top left shows the PC link; pc_link_poll watches the USB link.'),
 (('func', 'tb_text', 1), 'TOP BAR',
  'The top bar text: title, date and time, PC text; skipped parts when the picture already has them.'),
 (('func', 'glass_reset', 1), 'APPLYING THEMES, GLASS TILES, TILE DRAWING, FOOTER',
  'apply_theme / save_theme, the glass tile look, draw_tile (plate, icon, name, press), the page dots and arrows (built-in themes only).'),
 (('text', r'the Home page: glanceable widgets'), 'HOME PAGE: BATTERY, SD CARD, MEMORY, WEATHER, WIDGETS',
  'Reads power/SD/memory, draws the stat bars, the weather icons and text, and the whole Home page (draw_widgets).'),
 (('func', 'atelier_header', 1), 'DEAD CODE: ATELIER CAROUSEL (switched off, to be removed)',
  'The old rose-gold carousel layout. Never runs (layout is always 0). Remove only together with car_*, f_serif and the layout field.'),
 (('func', 'draw_menu', 1), 'TILE MENU DRAWING',
  'Draws a tile page: background, tiles, names, footer, jewel.'),
 (('func', 'clock_size', 1), 'CLOCK SCREEN',
  'The big clock, its position/size, the seconds bar timer and statistics, draw_clock.'),
 (('func', 'draw_frame', 1), 'PHOTO FRAME, PC SCREEN, SET TIME SCREEN AND THE MAIN render()',
  'Draws the photo frame, the PC (Display) screen, the Set Time screen and chooses what render() paints.'),
 (('func', 'exe_dir', 1), 'UPDATING THE LAUNCHER FROM THE PC',
  'C710auto.new on the card is swapped in by a temporary copy of the launcher.'),
 (('func', 'on_widget', 1), 'TOUCH INPUT',
  'on_down / on_move / on_up and the taps of every screen (home widgets, tiles, themes list, settings, clock...).'),
 (('func', 'capture_screen_bmp', 1), 'SCREENSHOT AND MIRROR REQUEST',
  'Saves the screen as a BMP (C710_screen_*.bmp) and answers the PC\'s mirror/screenshot request.'),
 (('func', 'kv_find', 1), 'INFORMATION FROM THE PC: CLOCK, WEATHER, BATTERY',
  'Reads the PC sync text (key=value), sets the clock, weather and the rest (apply_info), remembers time across resets.'),
 (('func', 'on_timer', 1), 'TIMERS',
  'The timer handler: clock tick, bar timer, slideshow, key timer, sync polling.'),
 (('func', 'WndProc', 1), 'WINDOW PROCEDURE',
  'Receives every Windows message and sends it to the right section.'),
 (('func', 'face_exists', 1), 'FONT SETUP AND PICTURE FILE ASSOCIATIONS',
  'Checks Tahoma / Courier New Romanian glyphs, creates the fonts, registers .bmp for the viewer.'),
 (('func', 'WinMain', 1), 'PROGRAM START (WinMain)',
  'Creates the window, loads settings and the theme, starts the timers and runs the message loop.'),
]


def code_lines(text):
    return strip_code(text).split('\n')


def line_states(text):
    """True for every line that BEGINS inside a /* */ comment"""
    st, res, i, n = None, [True if False else False], 0, len(text)
    res = [False]
    while i < n:
        c = text[i]
        nx = text[i + 1] if i + 1 < n else ''
        if st is None:
            if c == '/' and nx == '*': st = 'bc'; i += 2; continue
            if c == '/' and nx == '/': st = 'lc'; i += 2; continue
            if c == '"': st = 'str'
            elif c == "'": st = 'chr'
        elif st == 'bc':
            if c == '*' and nx == '/': st = None; i += 2; continue
        elif st == 'lc':
            if c == '\n': st = None
        elif st in ('str', 'chr'):
            if c == '\\': i += 2; continue
            if (st == 'str' and c == '"') or (st == 'chr' and c == "'"): st = None
            elif c == '\n': st = None
        if c == '\n':
            res.append(st == 'bc')
        i += 1
    return res


def definitions(text):
    """[(name, first line index (0-based) of the definition)] for top-level function definitions"""
    code = strip_code(text)
    out, depth, seg, seg_line, line = [], 0, [], None, 0
    for ch in code:
        if ch == '\n':
            line += 1
            if depth == 0 and seg:
                seg.append(' ')
            continue
        if ch == '{':
            if depth == 0:
                s = ''.join(seg).strip()
                if '(' in s and '=' not in s.split('(')[0] and not re.match(r'^(typedef|struct\s+\w+\s*$|enum|union)', s):
                    m = re.search(r'([A-Za-z_]\w*)\s*\(', s)
                    if m and m.group(1) not in ('if', 'while', 'for', 'switch'):
                        out.append((m.group(1), seg_line))
                seg, seg_line = [], None
            depth += 1
        elif ch == '}':
            depth -= 1
            if depth == 0:
                seg, seg_line = [], None
        elif depth == 0:
            if ch == ';':
                seg, seg_line = [], None
            else:
                if seg_line is None and not ch.isspace():
                    seg_line = line
                seg.append(ch)
    return out


def main(src, dst, mapfile):
    text = open(src, 'rb').read().decode('ascii').replace('\r\n', '\n')
    lines = text.split('\n')
    orig_code = ''.join(strip_code(text).split())
    defs = definitions(text)
    states = line_states(text)
    clines = code_lines(text)
    anchors = []
    for (anc, title, desc) in SECTIONS:
        ln = None
        if anc[0] == 'func':
            hits = [l for (n, l) in defs if n == anc[1]]
            if len(hits) >= anc[2]:
                ln = hits[anc[2] - 1]
        else:
            for i, l in enumerate(lines):
                if re.search(anc[1], l):
                    ln = i
                    break
        if ln is None:
            print('WARNING: anchor not found for', title, anc)
            continue
        cand = ln                                                   # walk up over the comment block that belongs to it
        while cand > 0 and lines[cand - 1].strip() != '' and clines[cand - 1].strip() == '':
            cand -= 1
        while cand < ln and states[cand]:
            cand += 1
        anchors.append((cand, ln, title, desc))
    anchors.sort()
    # function names per section (for "Main parts")
    bounds = [a[1] for a in anchors] + [len(lines)]
    blocks = []
    for k, (cand, ln, title, desc) in enumerate(anchors):
        names = [n for (n, l) in defs if bounds[k] <= l < bounds[k + 1]]
        names = [n for n in names if not n.startswith('WinMainX')]
        shown = ', '.join(names[:12]) + (' ... (+%d more)' % (len(names) - 12) if len(names) > 12 else '')
        blocks.append((k + 1, cand, title, desc, names, shown))

    def banner(num, title, desc, shown):
        out = ['/* ' + '=' * 92]
        out.append(' * SECTION %02d - %s' % (num, title))
        for chunk in wrap('What it does : ' + desc, 94):
            out.append(' * ' + chunk)
        for chunk in wrap('Main parts   : ' + (shown or '(declarations and data only)'), 94):
            out.append(' * ' + chunk)
        out.append(' ' + '=' * 93 + ' */')
        return out

    def wrap(s, w):
        words, cur, res = s.split(' '), '', []
        for wd in words:
            if len(cur) + len(wd) + 1 > w and cur:
                res.append(cur); cur = '              ' + wd
            else:
                cur = (cur + ' ' + wd) if cur else wd
        res.append(cur)
        return res

    toc_len = len(blocks) + 1
    top = TOP_BANNER.format(version=VERSION, n=len(blocks)).split('\n')
    # insert, from the bottom up
    new = list(lines)
    for (num, cand, title, desc, names, shown) in sorted(blocks, key=lambda b: -b[1]):
        new[cand:cand] = banner(num, title, desc, shown) + ['']
    body = new
    # table of contents with real line numbers
    toc_pos = None
    head = top + ['/* TABLE OF CONTENTS  (section number, title, line in this file)'] + ['@@TOC@@'] * len(blocks) + [' */', '']
    full = head + body
    final_pos = {}
    for i, l in enumerate(full):
        m = re.match(r'^ \* SECTION (\d+) - ', l)
        if m:
            final_pos[int(m.group(1))] = i + 1
    toc = [' *   S%02d  %-62s line %5d' % (num, title[:62], final_pos[num]) for (num, cand, title, desc, names, shown) in blocks]
    j = 0
    for i, l in enumerate(full):
        if l == '@@TOC@@':
            full[i] = toc[j]; j += 1
    # final positions shift by the TOC replacement only if lengths differ: they do not (1 line each)
    out_text = '\n'.join(full)
    # PROOF: the program text without comments is identical
    new_code = ''.join(strip_code(out_text).split())
    assert new_code == orig_code, 'CODE CHANGED - aborting'
    open(dst, 'w', newline='\n').write(out_text)
    print('sections labelled: %d of %d; lines %d -> %d; code identical (comments stripped): YES' % (len(blocks), len(SECTIONS), len(lines), len(full)))
    # project map
    strs = sorted(set(re.findall(r'L"((?:[^"\\]|\\.)*(?:\\\\Storage Card|\\\\Temp|\\\\Windows|\.txt|\.bmp|\.png|\.exe|\.wav)[^"]*)"', text)))
    pm = ['PROJECT MAP of C710auto.c  -  %s' % VERSION, '=' * 78, '',
          'Read this together with the table of contents at the top of C710auto.c. Every section has a number; search for',
          '"SECTION 12" in the file to jump to it. Sections are in file order; related code that grew later sits in a later section.', '']
    for (num, cand, title, desc, names, shown) in blocks:
        pm.append('SECTION %02d  %s   (line %d)' % (num, title, final_pos[num]))
        for chunk in wrap('what: ' + desc, 96): pm.append('    ' + chunk)
        for chunk in wrap('functions: ' + ', '.join(names[:40]) + (' ... (+%d)' % (len(names) - 40) if len(names) > 40 else ''), 96): pm.append('    ' + chunk)
        pm.append('')
    pm += ['FILES AND FOLDERS THE LAUNCHER TOUCHES (text found in the code)', '-' * 78]
    for s in strs:
        pm.append('    ' + s.replace('\\\\', '\\'))
    open(mapfile, 'w').write('\n'.join(pm) + '\n')
    print('project map written with', len(strs), 'file/folder names')


TOP_BANNER = """/* ##########################################################################################
 * C710auto.c  -  THE LAUNCHER OF THE MIO DIGIWALKER C710                      {version}
 * ##########################################################################################
 * WHAT THIS IS: one program (Windows CE .NET 4.2, ARM, 320x240, plain GDI) that replaces the device's
 * desktop: tile menu, Home page (clock, weather, battery, SD card, memory), photo frame, clock screen with a
 * seconds bar, themes (built-in, v1 .c7i files, and v2 PNG folders), sounds, LEDs, PC link (clock, weather,
 * Display/Mirror, updates), settings tile.  It is ONE file on purpose: the build on GitHub compiles this file.
 *
 * HOW TO READ IT: the table of contents below lists {n} numbered SECTIONs. Search the file for "SECTION 12" to jump
 * there. Each label says what the section does and names its main functions. PROJECT_MAP.txt lists the same
 * with ALL function names and the files/folders the launcher reads or writes.
 *
 * RULES FOR ANYBODY WHO EDITS THIS FILE (David, Claude, any other AI):
 *   1. Run  python tools/c710_verify.py  BEFORE and AFTER every change. It must say "everything is in order".
 *   2. NEVER delete a working feature or function to "tidy up". Dead code is removed only on purpose, in one pass, listed in CHANGELOG.
 *   3. Put new code in the section it belongs to (or add a new numbered section) and give it a short comment saying what it is.
 *   4. Keep the file plain ASCII (no curly quotes, no accents in the C text; Romanian letters come from ro_fix and font tables).
 *   5. Do not rename or reorder the "PURE BEGIN / PURE END" blocks: PC test tools read them.
 *   6. After a change: update CHANGELOG.txt (what, why, version), TODO_HANDOVER.txt and PROMISES.txt, then run
 *      python tools/c710_verify.py --update-baseline once the result is checked.
 *   7. The artwork contract (ARTWORK_CONTRACT.txt, the MASTER Blueprint Sketch layout) is FINAL: positions never move.
 *   8. If you are not sure, copy the project first:  python tools/c710_verify.py --snapshot
 * ##########################################################################################
 */"""

if __name__ == '__main__':
    if len(sys.argv) < 4:
        print(__doc__)
    else:
        main(sys.argv[1], sys.argv[2], sys.argv[3])
