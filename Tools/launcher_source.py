#!/usr/bin/env python3
"""Read or reconstruct the Mio C710 launcher from its ordered unity modules.

Usage:
    python Tools/launcher_source.py --check
    python Tools/launcher_source.py --assemble [output.c]
    python Tools/launcher_source.py --compare original_C710auto.c
"""
from pathlib import Path
import argparse
import re
import sys

ROOT = Path(__file__).resolve().parent.parent
MODULES = (
    "00_core.c", "10_graphics.c", "20_settings_tiles.c",
    "30_programs.c", "40_media.c", "50_interaction.c",
    "60_themes.c", "70_home_ui.c", "80_services.c", "90_runtime.c",
)
INCLUDE = re.compile(rb'^#include "(launcher/[a-z0-9_]+\.c)"\n', re.MULTILINE)
SECTION = re.compile(rb'^ \* SECTION (\d\d) - ', re.MULTILINE)


def read_launcher_bytes(path=None):
    entry = Path(path) if path is not None else ROOT / "C710auto.c"
    raw = entry.read_bytes()
    if b'#include "launcher/' not in raw:
        return raw  # original monolithic source is also supported
    actual = INCLUDE.findall(raw)
    expected = [("launcher/" + name).encode("ascii") for name in MODULES]
    if actual != expected:
        raise ValueError("launcher source fragments are missing or out of order")
    paths = [entry.parent / name.decode("ascii") for name in actual]
    missing = [str(p) for p in paths if not p.is_file()]
    if missing:
        raise ValueError("missing launcher modules: " + ", ".join(missing))
    return b"".join(p.read_bytes() for p in paths)


def read_launcher(path=None, encoding="latin-1"):
    return read_launcher_bytes(path).decode(encoding)


def check_source(raw):
    if any(b > 127 for b in raw):
        raise ValueError("launcher source is not pure ASCII")
    numbered = [int(n) for n in SECTION.findall(raw)]
    if numbered != list(range(1, 37)):
        raise ValueError("launcher section labels are not exactly 01..36 in order")
    if raw.count(b"PURE BEGIN") != raw.count(b"PURE END"):
        raise ValueError("PURE BEGIN/END blocks are not paired")
    if raw.count(b"FT PURE BEGIN") != 1 or raw.count(b"FT PURE END") != 1:
        raise ValueError("file-theme pure blocks missing or duplicated")
    if raw.count(b"BAR PURE BEGIN") != 1 or raw.count(b"BAR PURE END") != 1:
        raise ValueError("seconds-bar pure blocks missing or duplicated")
    if raw.count(b"int WINAPI WinMain(") != 1:
        raise ValueError("expected exactly one WinMain")
    return len(numbered)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    action = p.add_mutually_exclusive_group(required=True)
    action.add_argument("--check", action="store_true")
    action.add_argument("--assemble", nargs="?", const="_build/C710auto_amalgamated.c", metavar="OUTPUT")
    action.add_argument("--compare", metavar="ORIGINAL")
    args = p.parse_args(argv)
    try:
        raw = read_launcher_bytes()
        count = check_source(raw)
        if args.compare:
            if raw != Path(args.compare).read_bytes():
                raise ValueError("assembled launcher does not match reference byte-for-byte")
            print("PASS: expanded launcher matches original source byte-for-byte")
        elif args.assemble is not None:
            dest = ROOT / args.assemble
            if dest.resolve() == (ROOT / "C710auto.c").resolve():
                raise ValueError("refusing to overwrite the modular entry point")
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(raw)
            print("PASS: assembled %s (%d bytes)" % (dest, len(raw)))
        else:
            print("PASS: %d modules, %d sections, %d bytes" % (len(MODULES), count, len(raw)))
    except (OSError, ValueError) as e:
        print("FAIL: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
