#!/usr/bin/env python3
"""
c710_verify.py  -  the "magnifying glass" for the Mio C710 launcher project.

Run it BEFORE and AFTER every change, by anybody (David, Claude, any other AI):

    python tools/c710_verify.py                      checks every project .c file next to this tools folder
    python tools/c710_verify.py C710auto.c           checks one file
    python tools/c710_verify.py --update-baseline    (only after a change was checked and accepted) remembers the function list
    python tools/c710_verify.py --snapshot           copies the project files to _backups/<date-time>/ first

What it checks, per .c file:
  1  the text is plain ASCII (no strange characters that break the build)
  2  braces { } and brackets ( ) are balanced (a broken edit shows here at once)
  3  every #include "x.h" file exists
  4  no function is defined twice
  5  NO FUNCTION HAS DISAPPEARED compared with the baseline (tools/baseline/<file>.functions.txt); new ones are listed
  6  the launcher's section labels (SECTION nn) are in order and match the table of contents at the top
  7  the PURE BEGIN / PURE END test markers are still paired
Exit code 0 = everything fine, 1 = something to look at.   It never changes a source file.
"""
import os
import re
import sys
import shutil
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BASE = os.path.join(HERE, 'baseline')


def strip_code(text):
    """the text without comments, strings, character constants and # lines (line breaks are kept)"""
    out = []
    i, n = 0, len(text)
    state = None
    while i < n:
        c = text[i]
        nx = text[i + 1] if i + 1 < n else ''
        if state is None:
            if c == '/' and nx == '*':
                state = 'bc'; i += 2; continue
            if c == '/' and nx == '/':
                state = 'lc'; i += 2; continue
            if c == '"':
                state = 'str'; out.append('"'); i += 1; continue
            if c == "'":
                state = 'chr'; out.append("'"); i += 1; continue
            out.append(c); i += 1
        elif state == 'bc':
            if c == '*' and nx == '/':
                state = None; i += 2; continue
            out.append('\n' if c == '\n' else ' '); i += 1
        elif state == 'lc':
            if c == '\n':
                state = None; out.append('\n')
            i += 1
        elif state in ('str', 'chr'):
            q = '"' if state == 'str' else "'"
            if c == '\\':
                i += 2; continue
            if c == q:
                state = None; out.append(q); i += 1; continue
            if c == '\n':
                state = None
            i += 1
    code = ''.join(out)
    lines = code.split('\n')                                  # drop preprocessor lines (and their continuations)
    res, cont = [], False
    for ln in lines:
        if cont or ln.lstrip().startswith('#'):
            cont = ln.rstrip().endswith('\\')
            res.append('')
        else:
            res.append(ln)
    return '\n'.join(res)


def functions(code):
    """names of the functions DEFINED at the top level (not prototypes)"""
    names, depth, seg, i = [], 0, [], 0
    for ch in code:
        if ch == '{':
            if depth == 0:
                s = ''.join(seg).strip()
                if '(' in s and '=' not in s.split('(')[0] and not re.match(r'^(typedef|struct\s+\w+\s*$|enum|union)', s):
                    m = re.search(r'([A-Za-z_]\w*)\s*\(', s)
                    if m and m.group(1) not in ('if', 'while', 'for', 'switch', '__attribute__'):
                        names.append(m.group(1))
                seg = []
            depth += 1
        elif ch == '}':
            depth -= 1
            if depth == 0:
                seg = []
        elif depth == 0:
            if ch == ';':
                seg = []
            else:
                seg.append(ch)
    return names


def check_file(path, update=False):
    name = os.path.basename(path)
    problems, notes = [], []
    raw = open(path, 'rb').read()
    if name == 'C710auto.c' and b'#include "launcher/' in raw:
        try:
            from launcher_source import read_launcher_bytes
            raw = read_launcher_bytes(path)
        except (OSError, ValueError) as exc:
            problems.append('could not expand modular launcher: %s' % exc)

    try:
        text = raw.decode('ascii')
    except UnicodeDecodeError as e:
        text = raw.decode('latin-1')
        problems.append('not plain ASCII (first bad byte at %d)' % e.start)
    text = text.replace('\r\n', '\n')
    code = strip_code(text)
    b = p = 0
    bad_at = None
    for ln, line in enumerate(code.split('\n'), 1):
        for ch in line:
            if ch == '{': b += 1
            elif ch == '}': b -= 1
            elif ch == '(': p += 1
            elif ch == ')': p -= 1
        if (b < 0 or p < 0) and bad_at is None:
            bad_at = ln
    if b != 0 or p != 0 or bad_at:
        problems.append('brackets not balanced: braces %+d, parentheses %+d%s' % (b, p, ' (goes negative at line %d)' % bad_at if bad_at else ''))
    for m in re.finditer(r'^\s*#\s*include\s+"([^"]+)"', text, re.M):
        if not os.path.exists(os.path.join(os.path.dirname(path), m.group(1))):
            problems.append('include "%s" is missing next to %s' % (m.group(1), name))
    fn = functions(code)
    seen, dup = set(), set()
    for f in fn:
        if f in seen: dup.add(f)
        seen.add(f)
    if dup:
        problems.append('defined more than once: ' + ', '.join(sorted(dup)))
    bpath = os.path.join(BASE, name + '.functions.txt')
    if update:
        os.makedirs(BASE, exist_ok=True)
        open(bpath, 'w').write('\n'.join(sorted(seen)) + '\n')
        notes.append('baseline written: %d functions' % len(seen))
    elif os.path.exists(bpath):
        old = set(l.strip() for l in open(bpath) if l.strip())
        lost = sorted(old - seen)
        new = sorted(seen - old)
        if lost:
            problems.append('FUNCTIONS LOST since the baseline (%d): %s' % (len(lost), ', '.join(lost)))
        if new:
            notes.append('new functions since the baseline (%d): %s' % (len(new), ', '.join(new[:25]) + (' ...' if len(new) > 25 else '')))
    else:
        notes.append('no baseline yet (run with --update-baseline once the file is known good)')
    begins = len(re.findall(r'PURE BEGIN', text)); ends = len(re.findall(r'PURE END', text))
    if begins != ends:
        problems.append('PURE BEGIN/END markers do not pair (%d / %d)' % (begins, ends))
    secs = [(int(m.group(1)), m.group(2).strip()) for m in re.finditer(r'^\s*\*\s+SECTION\s+(\d+)\s+-\s+(.+)$', text, re.M)]
    if secs:
        nums = [s[0] for s in secs]
        if nums != sorted(nums) or len(set(nums)) != len(nums):
            problems.append('section labels are not in order / not unique: %s' % nums)
        toc = [int(m.group(1)) for m in re.finditer(r'^\s*\*\s+S(\d+)\s{2}', text, re.M)]
        if sorted(toc) != sorted(nums):
            problems.append('the table of contents at the top does not list the same sections as the labels (%d vs %d)' % (len(toc), len(nums)))
        notes.append('%d sections labelled' % len(secs))
    notes.append('%d lines, %d functions' % (text.count('\n') + 1, len(seen)))
    return problems, notes


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    flags = [a for a in sys.argv[1:] if a.startswith('--')]
    if '--snapshot' in flags:
        dst = os.path.join(ROOT, '_backups', time.strftime('%Y%m%d-%H%M'))
        os.makedirs(dst, exist_ok=True)
        n = 0
        for f in os.listdir(ROOT):
            if f.lower().endswith(('.c', '.h', '.py', '.txt', '.rc', '.yml', '.bat')):
                shutil.copy2(os.path.join(ROOT, f), dst)
                n += 1
        print('snapshot: %d files copied to %s' % (n, dst))
    files = [os.path.join(ROOT, a) if not os.path.isabs(a) and not os.path.exists(a) else a for a in args]
    if not files:
        files = sorted(os.path.join(ROOT, f) for f in os.listdir(ROOT) if f.lower().endswith('.c'))
    bad = 0
    for f in files:
        if not os.path.exists(f):
            print('MISSING FILE', f); bad += 1; continue
        problems, notes = check_file(f, update='--update-baseline' in flags)
        print('%s  %s' % ('PROBLEMS' if problems else 'ok      ', os.path.basename(f)))
        for pr in problems:
            print('     !!', pr)
        for nt in notes:
            print('     ..', nt)
        bad += len(problems)
    print('RESULT:', 'everything is in order' if not bad else '%d problem(s): look at them before building' % bad)
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
