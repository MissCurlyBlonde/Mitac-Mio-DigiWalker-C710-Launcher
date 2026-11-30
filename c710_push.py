"""
c710_push.py - send files to the C710 over the USB cable.

Update the launcher without touching the SD card (the C710 restarts into it by itself):
    python c710_push.py C710auto.exe

Send any other file:
    python c710_push.py launcher.txt "\\Storage Card\\launcher.txt"
    python c710_push.py song.mp3 "\\Storage Card\\Music\\song.mp3"

Before you start: WMDC must say Connected (tap the ActiveSync tile on the C710) and the
launcher must be running on the C710. Keep this file in the same folder as c710_display.py.
"""
import os
import sys
import time

from c710_display import Device, fatal

CARD = "\\Storage Card"


def connect():
    dev = Device()
    print("Connecting to the C710 (WMDC must say Connected)...")
    for _ in range(20):
        if dev.connect():
            return dev
        print("  not connected yet - tap the ActiveSync tile on the C710")
        time.sleep(2)
    fatal("Could not connect. Check that WMDC says Connected.")


def push(dev, local, remote):
    data = open(local, "rb").read()
    started = time.time()
    last = [0.0]

    def progress(done, total):
        if time.time() - last[0] > 0.5 or done == total:
            last[0] = time.time()
            rate = done / max(time.time() - started, 0.01) / 1024
            print("\r  %d%%  (%d of %d KB, %d KB/s)   " % (100 * done // total, done // 1024,
                                                         total // 1024, rate), end="", flush=True)

    ok = dev.write_file(remote, data, progress)
    print()
    return ok


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return
    local = sys.argv[1]
    if not os.path.isfile(local):
        fatal("File not found: %s" % local)
    dev = connect()
    try:
        name = os.path.basename(local)
        if len(sys.argv) < 3 and name.lower() == "c710auto.exe":
            # launcher update: write it under a temporary name, then rename it, so the launcher
            # never sees a half-written file
            part, new = CARD + "\\C710auto.part", CARD + "\\C710auto.new"
            dev.delete(part)
            dev.delete(new)
            print("Sending the new launcher (%d KB)..." % (os.path.getsize(local) // 1024))
            if not push(dev, local, part) or not dev.move(part, new):
                fatal("Sending failed. Is the SD card in the C710?")
            print("Sent. Waiting for the C710 to install it...")
            for _ in range(40):
                time.sleep(1)
                if not dev.exists(new):
                    print("Done - the launcher on the C710 has been updated and restarted.")
                    print("(The previous version is kept on the card as C710auto.old.)")
                    return
            print("The file is on the card, but the launcher did not pick it up yet.")
            print("Is the launcher running on the C710? It checks every few seconds.")
        else:
            remote = sys.argv[2] if len(sys.argv) > 2 else CARD + "\\" + name
            print("Sending %s to %s ..." % (name, remote))
            if push(dev, local, remote):
                print("Done.")
            else:
                fatal("Sending failed. Is the SD card in the C710?")
    finally:
        dev.close()


if __name__ == "__main__":
    main()
