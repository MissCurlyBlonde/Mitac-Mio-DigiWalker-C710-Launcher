"""
c710_sync.py - keeps the Mio C710's clock and weather right, from this PC

The C710 forgets the time whenever it is switched off. While it is connected (Windows Mobile
Device Center says "Connected"), this script sends it the PC's date and time, and the weather,
every 30 seconds. The launcher sets its clock from that and shows the weather on the Home page.

  python c710_sync.py                      run it (leave the window open, or minimise it)
  python c710_sync.py --test               show what would be sent, without a device
  python c710_sync.py --lat 45.64 --lon 25.59    another place (default is Brasov)
  python c710_sync.py --every 60           seconds between pushes
  python c710_sync.py --no-weather         time only

Nothing to install: it only uses what comes with Python and Windows Mobile Device Center.
The weather comes from open-meteo.com (free, no account); this PC fetches it, the C710 never
goes online.
"""
import argparse
import ctypes
import json
import subprocess
import sys
import time
import urllib.request
from ctypes import wintypes

DEV_TMP = "\\Temp\\c710info.new"
DEV_FINAL = "\\Temp\\c710info.txt"      # the launcher reads this and deletes it
DEV_REQ = "\\Temp\\c710want.txt"        # the launcher creates this when you tap the weather: "fresh weather now"
DEV_BEAT = "\\Temp\\c710pc.txt"         # v19: "the PC is here" - the launcher reads and deletes it; its top-bar dot glows green meanwhile

GENERIC_WRITE = 0x40000000
CREATE_ALWAYS = 2
FILE_ATTRIBUTE_NORMAL = 0x80
INVALID_ATTR = 0xFFFFFFFF
INVALID_HANDLE = ctypes.c_void_p(-1).value
CREATE_NO_WINDOW = 0x08000000

WEATHER_URL = ("https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
               "&current=temperature_2m,apparent_temperature,weather_code,is_day"
               "&daily=temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=1")


# ---------- the weather ----------
def parse_open_meteo(data):
    """Turns the service's answer into whole numbers for the launcher (or None)."""
    cur = data["current"]
    day = data["daily"]
    return {
        "temp": int(round(cur["temperature_2m"])),
        "feel": int(round(cur["apparent_temperature"])),
        "code": int(cur["weather_code"]),
        "day": int(cur["is_day"]),
        "hi": int(round(day["temperature_2m_max"][0])),
        "lo": int(round(day["temperature_2m_min"][0])),
    }


def fetch_weather(lat, lon):
    try:
        url = WEATHER_URL % (lat, lon)
        with urllib.request.urlopen(url, timeout=12) as resp:
            return parse_open_meteo(json.load(resp))
    except Exception as e:                       # offline, service down, odd answer ...
        print("  weather: could not fetch (%s)" % (e,))
        return None


def build_info(wx):
    """The little text file the launcher reads. Whole numbers only, one 'key=value' per line."""
    t = time.localtime()
    lines = ["y=%d" % t.tm_year, "mo=%d" % t.tm_mon, "d=%d" % t.tm_mday,
             "h=%d" % t.tm_hour, "mi=%d" % t.tm_min, "s=%d" % t.tm_sec]
    if wx:
        lines += ["wx=1", "temp=%d" % wx["temp"], "feel=%d" % wx["feel"], "code=%d" % wx["code"],
                  "day=%d" % wx["day"], "hi=%d" % wx["hi"], "lo=%d" % wx["lo"]]
    else:
        lines.append("wx=0")
    return ("\n".join(lines) + "\n").encode("ascii")


# ---------- the link to the device (same plumbing as c710_display.py) ----------
def fatal(msg):
    print("\n" + msg)
    sys.exit(1)


def ensure_services():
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


class RAPIINIT(ctypes.Structure):
    _fields_ = [("cbSize", wintypes.DWORD), ("heRapiInit", wintypes.HANDLE),
                ("hrRapiInit", ctypes.c_long)]


def load_rapi():
    last = None
    for name in ("rapi.dll", r"C:\Windows\System32\rapi.dll", r"C:\Windows\SysWOW64\rapi.dll"):
        try:
            return ctypes.WinDLL(name)
        except OSError as e:
            last = e
    bits = "64" if sys.maxsize > 2 ** 32 else "32"
    fatal("Could not load rapi.dll (%s).\nIt comes with Windows Mobile Device Center. "
          "Your Python is %s-bit; rapi.dll has to match." % (last, bits))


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
                                   ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p]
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

    def connect(self, timeout_ms=4000):
        info = RAPIINIT()
        info.cbSize = ctypes.sizeof(RAPIINIT)
        if self.r.CeRapiInitEx(ctypes.byref(info)) != 0:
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

    def write_file(self, path, data):
        r = self.r
        h = r.CeCreateFile(path, GENERIC_WRITE, 0, None, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, None)
        if h is None or h == INVALID_HANDLE:
            return False
        written = wintypes.DWORD(0)
        ok = bool(r.CeWriteFile(h, bytes(data), len(data), ctypes.byref(written), None)) \
            and written.value == len(data)
        r.CeCloseHandle(h)
        return ok

    def exists(self, path):
        return self.r.CeGetFileAttributes(path) != INVALID_ATTR

    def delete(self, path):
        return bool(self.r.CeDeleteFile(path))

    def push(self, data):
        """Write to a temp name and rename, so the C710 never reads half a file."""
        if not self.write_file(DEV_TMP, data):
            return False
        if self.r.CeGetFileAttributes(DEV_FINAL) != INVALID_ATTR:     # the last one was not collected
            self.r.CeDeleteFile(DEV_FINAL)
        return bool(self.r.CeMoveFile(DEV_TMP, DEV_FINAL))


# ---------- main ----------
def main():
    ap = argparse.ArgumentParser(description="Sends the PC's time and the weather to the Mio C710.")
    ap.add_argument("--lat", type=float, default=45.6427, help="latitude (default: Brasov)")
    ap.add_argument("--lon", type=float, default=25.5887, help="longitude (default: Brasov)")
    ap.add_argument("--every", type=int, default=30, help="seconds between pushes (default 30)")
    ap.add_argument("--weather-every", type=int, default=600, help="seconds between weather updates")
    ap.add_argument("--no-weather", action="store_true", help="send the time only")
    ap.add_argument("--test", action="store_true", help="print what would be sent and quit")
    args = ap.parse_args()

    wx = None if args.no_weather else fetch_weather(args.lat, args.lon)
    if args.test:
        print(build_info(wx).decode("ascii"))
        return

    ensure_services()
    dev = Device()
    wx_at = time.time()
    wx_ok_at = wx_at if wx else 0
    was_up = False
    print("Sending the time%s to the C710 every %d s. Press Ctrl+C to stop."
          % ("" if args.no_weather else " and the weather", args.every))
    try:
        while True:
            if not args.no_weather and time.time() - wx_at >= args.weather_every:
                fresh = fetch_weather(args.lat, args.lon)
                wx_at = time.time()
                if fresh:
                    wx, wx_ok_at = fresh, wx_at
                elif time.time() - wx_ok_at > 3 * 3600:
                    wx = None                                  # too old to be worth showing
            if not dev.up:
                if not dev.connect():
                    if was_up:
                        print("C710 disconnected. Waiting ...")
                        was_up = False
                    time.sleep(5)
                    continue
                print("C710 connected.")
                was_up = True
            if dev.push(build_info(wx)):
                dev.write_file(DEV_BEAT, b"1\n")                  # v19: tells the C710 the PC is here (its top-bar dot glows)
                print("  %s  sent%s" % (time.strftime("%H:%M:%S"),
                                        "" if wx is None else "  (%d C, feels like %d C)" % (wx["temp"], wx["feel"])))
            else:
                print("  could not write to the C710; reconnecting")
                dev.close()
                continue
            # wait for the next push, but answer a tap on the C710's weather card within a couple of seconds
            next_push = time.time() + max(5, args.every)
            while time.time() < next_push:
                time.sleep(2)
                try:
                    asked = dev.up and dev.exists(DEV_REQ)
                    if dev.up and not dev.exists(DEV_BEAT) and not dev.write_file(DEV_BEAT, b"1\n"):
                        raise OSError("heartbeat not written")      # the cable is gone: reconnect at the next push
                except Exception:
                    asked = False
                    if dev.up:
                        dev.close()
                        was_up = True
                        break
                if asked:
                    dev.delete(DEV_REQ)
                    print("  the C710 asked for fresh weather")
                    if not args.no_weather:
                        fresh = fetch_weather(args.lat, args.lon)
                        wx_at = time.time()
                        if fresh:
                            wx, wx_ok_at = fresh, wx_at
                    break                                       # push straight away
    except KeyboardInterrupt:
        print("\nStopped.")
    finally:
        dev.close()


if __name__ == "__main__":
    main()
