"""
c710_display.py - show part of your PC screen on the Mio DigiWalker C710.

How it works: Windows Mobile Device Center (WMDC) gives the PC a file connection
to the C710 over the USB cable (called RAPI). This script grabs your screen,
shrinks it to 320x240, and writes it to \\Temp\\c710frame.bmp on the device. The
"PC screen" tile in the C710 launcher draws it and deletes the file, which tells
this script it can send the next frame.

Before running:
  1. WMDC must show "Connected" (cable plugged in, C710 on).
  2. On the C710 open the launcher and tap "PC screen".
  3. pip install mss pillow numpy lz4      (only once; lz4 makes the picture compression fast)

Usage:
  python c710_display.py                 mirror the primary monitor (blurred background, no black bars)
  python c710_display.py --monitor 2     mirror monitor 2 (e.g. a virtual display)
  python c710_display.py --region 0,0,640,480   mirror just that box (left,top,width,height)
  python c710_display.py --test          send a pink test picture (no screen capture)
  python c710_display.py --bars          plain black bars instead of the blurred background
  python c710_display.py --fill          crop to 4:3: no bars, but the edges get cut off
  python c710_display.py --fill --anchor left   keep the left side when cropping
  python c710_display.py --stretch       squeeze everything to 320x240 (looks squashed)
  python c710_display.py --full          always send whole pictures (only for an old launcher)

The script runs with a watchdog: if the connection to the C710 drops or hangs, it restarts
the Windows Mobile services on the PC if needed and reconnects by itself. On the C710 side,
the PC screen tile restarts ActiveSync automatically. Stop everything with Ctrl+C.
(Run it from a terminal opened as Administrator so it can restart the Windows services.)
  python c710_display.py --no-watchdog   run without the watchdog (for troubleshooting)
"""
import argparse
import ctypes
import os
import struct
import subprocess
import sys
import threading
import time
from ctypes import wintypes

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

try:                                   # pip install lz4  (much faster; the built-in fallback also works)
    import lz4.block as _lz4
except ImportError:
    _lz4 = None

W, H = 320, 240
DEV_TMP = "\\Temp\\c710frame.new"
DEV_FINAL = "\\Temp\\c710frame.bmp"
DEV_NEED = "\\Temp\\c710need.txt"     # the C710 creates this when it wants a full picture
KEYFRAME = 6.0           # send a complete picture at least this often (also keeps the C710 "alive")

GENERIC_WRITE = 0x40000000
CREATE_ALWAYS = 2
FILE_ATTRIBUTE_NORMAL = 0x80
INVALID_ATTR = 0xFFFFFFFF
INVALID_HANDLE = ctypes.c_void_p(-1).value


CREATE_NO_WINDOW = 0x08000000


def fatal(msg):
    print(msg)
    sys.exit(2)                       # exit code 2 = "don't bother restarting"


def ensure_services():
    """Make sure the Windows services behind Windows Mobile Device Center are running."""
    for svc in ("WcesComm", "RapiMgr"):
        try:
            out = subprocess.run(["sc", "query", svc], capture_output=True, text=True,
                                 creationflags=CREATE_NO_WINDOW).stdout
            if "STOPPED" in out:
                print("Starting Windows service %s ..." % svc)
                subprocess.run(["net", "start", svc], capture_output=True, text=True,
                               creationflags=CREATE_NO_WINDOW)
        except OSError:
            return


def supervise(argv):
    """Run the real work in a child process and restart it if it dies or hangs."""
    cmd = [sys.executable, "-u", os.path.abspath(__file__), "--child"] + argv
    print("Starting the C710 display with the watchdog on. Press Ctrl+C to stop.")
    while True:
        ensure_services()
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, bufsize=1)
        last = [time.time()]

        def pump(p=proc, stamp=last):
            for line in p.stdout:
                print(line, end="", flush=True)
                stamp[0] = time.time()

        threading.Thread(target=pump, daemon=True).start()
        try:
            while proc.poll() is None:
                time.sleep(1)
                if time.time() - last[0] > 40:
                    print("No sign of life for 40 seconds - restarting the connection...")
                    proc.kill()
                    break
        except KeyboardInterrupt:
            proc.terminate()
            try:
                proc.wait(5)
            except subprocess.TimeoutExpired:
                proc.kill()
            print("\nStopped.")
            return
        proc.wait()
        if proc.returncode in (0, 2):
            return
        print("Restarting in 3 seconds...")
        time.sleep(3)


class RAPIINIT(ctypes.Structure):
    _fields_ = [("cbSize", wintypes.DWORD),
                ("heRapiInit", wintypes.HANDLE),
                ("hrRapiInit", ctypes.c_long)]


def load_rapi():
    last = None
    for name in ("rapi.dll", r"C:\Windows\System32\rapi.dll",
                 r"C:\Windows\SysWOW64\rapi.dll"):
        try:
            return ctypes.WinDLL(name)
        except OSError as e:
            last = e
    bits = "64" if sys.maxsize > 2**32 else "32"
    fatal(
        "Could not load rapi.dll (%s).\n"
        "This comes with Windows Mobile Device Center. Your Python is %s-bit; "
        "rapi.dll has to match that." % (last, bits))


class Device:
    def __init__(self):
        self.r = load_rapi()
        r = self.r
        k32 = ctypes.WinDLL("kernel32")
        self.k32 = k32
        k32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
        k32.CloseHandle.argtypes = [wintypes.HANDLE]
        r.CeRapiInitEx.argtypes = [ctypes.POINTER(RAPIINIT)]
        r.CeRapiInitEx.restype = ctypes.c_long
        r.CeCreateFile.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                   ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD,
                                   ctypes.c_void_p]
        r.CeCreateFile.restype = ctypes.c_void_p
        r.CeWriteFile.argtypes = [ctypes.c_void_p, ctypes.c_char_p, wintypes.DWORD,
                                  ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
        r.CeWriteFile.restype = wintypes.BOOL
        r.CeCloseHandle.argtypes = [ctypes.c_void_p]
        r.CeCloseHandle.restype = wintypes.BOOL
        r.CeGetFileAttributes.argtypes = [wintypes.LPCWSTR]
        r.CeGetFileAttributes.restype = wintypes.DWORD
        r.CeMoveFile.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
        r.CeMoveFile.restype = wintypes.BOOL
        r.CeDeleteFile.argtypes = [wintypes.LPCWSTR]
        r.CeDeleteFile.restype = wintypes.BOOL
        self.up = False

    def connect(self, timeout_ms=5000):
        info = RAPIINIT()
        info.cbSize = ctypes.sizeof(RAPIINIT)
        hr = self.r.CeRapiInitEx(ctypes.byref(info))
        if hr != 0:
            return False
        res = self.k32.WaitForSingleObject(info.heRapiInit, timeout_ms)
        self.k32.CloseHandle(info.heRapiInit)
        self.up = (res == 0 and info.hrRapiInit == 0)
        if not self.up:
            self.r.CeRapiUninit()
        return self.up

    def close(self):
        if self.up:
            self.r.CeRapiUninit()
            self.up = False

    def exists(self, path):
        return self.r.CeGetFileAttributes(path) != INVALID_ATTR

    def mkdir(self, path):
        self.r.CeCreateDirectory.argtypes = [wintypes.LPCWSTR, ctypes.c_void_p]
        self.r.CeCreateDirectory.restype = wintypes.BOOL
        return bool(self.r.CeCreateDirectory(path, None))

    def move(self, src, dst):
        return bool(self.r.CeMoveFile(src, dst))

    def listdir(self, pattern):
        """File names matching a pattern like \\Storage Card\\Frame\\*.bmp"""
        class FILETIME(ctypes.Structure):
            _fields_ = [("lo", wintypes.DWORD), ("hi", wintypes.DWORD)]

        class CE_FIND_DATA(ctypes.Structure):
            _fields_ = [("attr", wintypes.DWORD), ("ct", FILETIME), ("at", FILETIME),
                        ("wt", FILETIME), ("sizehi", wintypes.DWORD), ("sizelo", wintypes.DWORD),
                        ("oid", wintypes.DWORD), ("name", ctypes.c_wchar * 260)]

        r = self.r
        r.CeFindFirstFile.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(CE_FIND_DATA)]
        r.CeFindFirstFile.restype = ctypes.c_void_p
        r.CeFindNextFile.argtypes = [ctypes.c_void_p, ctypes.POINTER(CE_FIND_DATA)]
        r.CeFindNextFile.restype = wintypes.BOOL
        r.CeFindClose.argtypes = [ctypes.c_void_p]
        names = []
        fd = CE_FIND_DATA()
        h = r.CeFindFirstFile(pattern, ctypes.byref(fd))
        if h is None or h == INVALID_HANDLE:
            return names
        while True:
            if not (fd.attr & 0x10):
                names.append(fd.name)
            if not r.CeFindNextFile(h, ctypes.byref(fd)):
                break
        r.CeFindClose(h)
        return names

    def write_file(self, path, data, progress=None):
        r = self.r
        h = r.CeCreateFile(path, GENERIC_WRITE, 0, None, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, None)
        if h is None or h == INVALID_HANDLE:
            return False
        ok = True
        view = memoryview(data)
        pos = 0
        while pos < len(data):
            chunk = bytes(view[pos:pos + 32768])
            written = wintypes.DWORD(0)
            if not r.CeWriteFile(h, chunk, len(chunk), ctypes.byref(written), None) \
                    or written.value != len(chunk):
                ok = False
                break
            pos += len(chunk)
            if progress:
                progress(pos, len(data))
        r.CeCloseHandle(h)
        return ok

    def delete(self, path):
        self.r.CeDeleteFile(path)

    def send_frame(self, bmp):
        """Write to a temp name, then rename, so the C710 never sees a half-written file."""
        if not self.write_file(DEV_TMP, bmp):
            return False
        return bool(self.r.CeMoveFile(DEV_TMP, DEV_FINAL))


BAYER = np.array([[0, 4, 1, 5], [6, 2, 7, 3], [1, 5, 0, 4], [7, 3, 6, 2]], dtype=np.uint16)
_DITHER = np.tile(BAYER, (H // 4, W // 4))[:, :, None]


def to_pixels(img):
    """320x240 RGB image -> 2D array of 16-bit (5-5-5) pixels, top row first.
    A fixed 4x4 dither pattern is added first so smooth gradients (like the blurred
    backdrop) don't show colour bands on the C710's 15-bit screen."""
    a = np.asarray(img.convert("RGB"), dtype=np.uint16)
    a = np.minimum(a + _DITHER, 255)
    return ((a[:, :, 0] >> 3) << 10) | ((a[:, :, 1] >> 3) << 5) | (a[:, :, 2] >> 3)


def lz4_compress(data):
    """LZ4 block format. Uses the lz4 package when installed, else a simple built-in encoder."""
    if _lz4 is not None:
        return _lz4.compress(data, store_size=False)
    n = len(data)
    out = bytearray()
    anchor = 0
    i = 0
    table = {}

    def emit(lits, mlen, off, last=False):
        ln = len(lits)
        out.append((min(ln, 15) << 4) | (0 if last else min(mlen - 4, 15)))
        if ln >= 15:
            r = ln - 15
            while r >= 255:
                out.append(255)
                r -= 255
            out.append(r)
        out.extend(lits)
        if last:
            return
        out.extend(off.to_bytes(2, "little"))
        if mlen - 4 >= 15:
            r = mlen - 4 - 15
            while r >= 255:
                out.append(255)
                r -= 255
            out.append(r)

    limit = n - 12
    while i < limit:
        key = data[i:i + 4]
        cand = table.get(key)
        table[key] = i
        if cand is not None and i - cand < 65536:
            m = 4
            while i + m < n - 5 and data[cand + m] == data[i + m]:
                m += 1
            emit(data[anchor:i], m, i - cand)
            i += m
            anchor = i
        else:
            i += 1
    emit(data[anchor:], 0, 0, last=True)
    return bytes(out)


TILE = 16


def dirty_rects(prev, cur):
    """Rectangles (x0, y0, x1, y1 in pixels) that cover everything that changed,
    built from 16x16 blocks. Returns [] if nothing changed."""
    diff = prev != cur
    t = diff.reshape(H // TILE, TILE, W // TILE, TILE).any(axis=(1, 3))
    if not t.any():
        return []
    runs = []
    for ty in range(H // TILE):
        tx = 0
        row = t[ty]
        while tx < W // TILE:
            if row[tx]:
                s0 = tx
                while tx < W // TILE and row[tx]:
                    tx += 1
                runs.append([s0, ty, tx, ty + 1])
            else:
                tx += 1
    merged = []
    for r in runs:                                   # stack identical runs into taller rectangles
        for m in merged:
            if m[0] == r[0] and m[2] == r[2] and m[3] == r[1]:
                m[3] = r[3]
                break
        else:
            merged.append(r)
    if len(merged) > 8:                              # too fragmented: one box around everything
        merged = [[min(m[0] for m in merged), min(m[1] for m in merged),
                   max(m[2] for m in merged), max(m[3] for m in merged)]]
    return [(m[0] * TILE, m[1] * TILE, m[2] * TILE, m[3] * TILE) for m in merged]


def encode_rects(px, rects):
    """One file for the C710: "C7M2", count, then each rectangle raw or LZ4-compressed."""
    parts = []
    for (x0, y0, x1, y1) in rects:
        raw = np.ascontiguousarray(px[y0:y1, x0:x1]).astype("<u2").tobytes()
        comp = lz4_compress(raw)
        if len(comp) < len(raw) * 0.92:
            data, flag = comp, 1
        else:
            data, flag = raw, 0
        parts.append(struct.pack("<HHHHBI", x0, y0, x1 - x0, y1 - y0, flag, len(data)) + data)
    return b"C7M2" + struct.pack("<H", len(parts)) + b"".join(parts)


# ---- the older single-rectangle BMP format (only for launchers from before the faster mirroring) ----
def make_bmp(px, rect=(0, 0, W, H)):
    x0, y0, x1, y1 = rect
    sub = px[y0:y1, x0:x1][::-1]
    pix = np.ascontiguousarray(sub).astype("<u2").tobytes()
    hdr = b"BM" + struct.pack("<IHHI", 54 + len(pix), 0, 0, 54)
    hdr += struct.pack("<IiiHHIIiiII", 40, x1 - x0, y1 - y0, 1, 16, 0, len(pix), x0, y0, 0, 0)
    return hdr + pix


def changed_rect(prev, cur):
    diff = prev != cur
    rows = np.flatnonzero(diff.any(axis=1))
    if rows.size == 0:
        return None
    cols = np.flatnonzero(diff.any(axis=0))
    x0 = int(cols[0]) & ~1
    x1 = min(W, (int(cols[-1]) + 2) & ~1)
    return (x0, int(rows[0]), x1, int(rows[-1]) + 1)


def crop_to_fill(img, anchor):
    """Crop to the C710's 4:3 shape (cuts the edges, no black bars)."""
    iw, ih = img.size
    if iw * H > ih * W:                       # too wide: cut the sides
        nw = ih * W // H
        x = {"left": 0, "right": iw - nw}.get(anchor, (iw - nw) // 2)
        return img.crop((x, 0, x + nw, ih))
    nh = iw * H // W                          # too tall: cut top/bottom
    y = {"top": 0, "bottom": ih - nh}.get(anchor, (ih - nh) // 2)
    return img.crop((0, y, iw, y + nh))


def fit(img, style, anchor="center"):
    """Make a 320x240 picture from a screenshot.
    style: blur (whole screen, blurred copy fills the bars), bars (black bars),
           fill (crop edges), stretch (squash)."""
    if style == "stretch":
        return img.resize((W, H), Image.BILINEAR)
    if style == "fill":
        return crop_to_fill(img, anchor).resize((W, H), Image.BILINEAR)
    scale = min(W / img.width, H / img.height)
    nw, nh = max(1, int(img.width * scale)), max(1, int(img.height * scale))
    factor = int(min(img.width / nw, img.height / nh))
    if factor >= 2:                          # 4x faster: average whole blocks of pixels first
        img = img.reduce(factor)
    small = img.resize((nw, nh), Image.BILINEAR)
    if style == "blur" and (nw != W or nh != H):
        # a tiny, stretched-up, softened and dimmed copy of the screen as the backdrop
        bg = crop_to_fill(img, "center").resize((40, 30), Image.BILINEAR)
        bg = bg.resize((W, H), Image.BILINEAR).filter(ImageFilter.GaussianBlur(6))
        canvas = ImageEnhance.Brightness(bg).enhance(0.6)
    else:
        canvas = Image.new("RGB", (W, H), (0, 0, 0))
    canvas.paste(small, ((W - nw) // 2, (H - nh) // 2))
    return canvas


def test_picture(n):
    img = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = y / (H - 1)
        d.line([(0, y), (W, y)], fill=(int(250 - 90 * t), int(120 - 60 * t), int(180 - 40 * t)))
    d.rounded_rectangle([20, 70, 300, 170], radius=18, outline=(255, 255, 255), width=3)
    d.text((40, 90), "Hello from your PC!", fill=(255, 255, 255))
    d.text((40, 120), "frame %d" % n, fill=(255, 235, 245))
    return img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--monitor", type=int, default=1, help="1 = primary monitor")
    ap.add_argument("--region", help="left,top,width,height of a box to mirror")
    ap.add_argument("--test", action="store_true", help="send a test picture")
    ap.add_argument("--bars", action="store_true", help="black bars instead of a blurred backdrop")
    ap.add_argument("--stretch", action="store_true",
                    help="squeeze the whole picture to 4:3 (looks squashed)")
    ap.add_argument("--fill", action="store_true",
                    help="crop to 4:3 so there are no bars (edges are cut off)")
    ap.add_argument("--anchor", default="center",
                    choices=["left", "center", "right", "top", "bottom"],
                    help="with --fill: which part to keep")
    ap.add_argument("--legacy", "--full", dest="legacy", action="store_true",
                    help="use the old slower format (only for a launcher from before the faster mirroring)")
    ap.add_argument("--no-watchdog", action="store_true", help="run without the watchdog")
    ap.add_argument("--child", action="store_true", help=argparse.SUPPRESS)
    args = ap.parse_args()
    if not args.child and not args.no_watchdog:
        supervise([a for a in sys.argv[1:] if a != "--no-watchdog"])
        return
    style = "stretch" if args.stretch else "fill" if args.fill else "bars" if args.bars else "blur"

    sct = None
    if not args.test:
        import mss
        sct = (getattr(mss, "MSS", None) or mss.mss)()
        if args.region:
            l, t, w, h = [int(v) for v in args.region.split(",")]
            area = {"left": l, "top": t, "width": w, "height": h}
        else:
            if args.monitor >= len(sct.monitors):
                fatal("No monitor %d. Monitors found: %d" % (args.monitor, len(sct.monitors) - 1))
            area = sct.monitors[args.monitor]

    dev = Device()
    print("Connecting to the C710 (WMDC must say Connected)...")
    while not dev.connect():
        print("  not connected yet - is the C710 on the PC screen tile (or did you tap ActiveSync)?")
        time.sleep(2)
    print("Connected. Tap 'PC screen' on the C710. Sending...  (Ctrl+C to stop)")

    if _lz4 is None:
        print("Tip: 'pip install lz4' makes the compression much faster.")
    prev = None              # pixels the C710 currently shows
    last_key = 0.0           # when we last sent a complete picture
    last_need = 0.0
    frames = 0
    sent_bytes = 0
    t_cap = t_enc = t_send = 0.0
    t0 = time.time()
    n = 0
    stuck_since = None
    FULL = [(0, 0, W, H)]
    try:
        while True:
            now = time.time()
            if now - t0 >= 5:                       # status line every 5 seconds (also the heartbeat)
                k = max(frames, 1)
                print("%.1f updates/second, %d KB/second   (capture %d ms, compress %d ms, send %d ms each)" %
                      (frames / (now - t0), sent_bytes / 1024 / (now - t0),
                       t_cap * 1000 / k, t_enc * 1000 / k, t_send * 1000 / k))
                frames, sent_bytes, t0 = 0, 0, now
                t_cap = t_enc = t_send = 0.0

            need = False                            # the C710 asks for a complete picture when it starts
            if now - last_need >= 1.0:
                last_need = now
                need = dev.exists(DEV_NEED)
                if need:
                    dev.delete(DEV_NEED)

            # 1. get the next picture ready (the C710 may still be busy with the previous one)
            tc = time.time()
            if args.test:
                n += 1
                img = test_picture(n)
            else:
                shot = sct.grab(area)
                img = Image.frombytes("RGB", shot.size, shot.bgra, "raw", "BGRX")
                img = fit(img, style, args.anchor)
            px = to_pixels(img)
            t_cap += time.time() - tc

            te = time.time()
            keyframe = need or prev is None or te - last_key >= KEYFRAME
            if args.legacy:
                rect = (0, 0, W, H)
                if not keyframe:
                    r = changed_rect(prev, px)
                    if r is None:
                        time.sleep(0.08)
                        continue
                    if (r[2] - r[0]) * (r[3] - r[1]) < 0.6 * W * H:
                        rect = r
                payload = make_bmp(px, rect)
                full = rect == (0, 0, W, H)
            else:
                if keyframe:
                    rects = FULL
                else:
                    rects = dirty_rects(prev, px)
                    if not rects:                   # nothing moved: rest a little (saves PC power)
                        time.sleep(0.08)
                        continue
                    area_px = sum((x1 - x0) * (y1 - y0) for x0, y0, x1, y1 in rects)
                    if area_px > 0.6 * W * H:
                        rects = FULL
                payload = encode_rects(px, rects)
                full = rects == FULL
            t_enc += time.time() - te

            # 2. wait until the C710 has picked up the previous file
            waited = 0.0
            while dev.exists(DEV_FINAL):
                time.sleep(0.008)
                waited += 0.008
                if waited > 0.3:
                    break
            if waited > 0.3:                        # still busy: look at the screen again instead
                if stuck_since is None:
                    stuck_since = time.time()
                elif time.time() - stuck_since > 10:
                    print("The C710 is not picking up pictures - open 'PC screen' on it.")
                    stuck_since = time.time()
                continue
            stuck_since = None

            # 3. send
            ts = time.time()
            ok = dev.send_frame(payload)
            t_send += time.time() - ts
            if not ok:
                print("Send failed - connection lost. Reconnecting...")
                dev.close()
                ensure_services()
                while not dev.connect():
                    print("  waiting for the C710 to come back...")
                    time.sleep(2)
                prev = None
                continue
            prev = px
            if full:
                last_key = time.time()
            frames += 1
            sent_bytes += len(payload)
            if args.test:
                time.sleep(0.5)
    except KeyboardInterrupt:
        print("\nStopped.")
    except Exception as e:                          # let the watchdog restart us
        print("Error: %r" % (e,))
        sys.exit(1)
    finally:
        dev.close()


if __name__ == "__main__":
    main()
