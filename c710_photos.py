"""
c710_photos.py - get your photos onto the C710: resize them to fit its screen (with a soft
blurred backdrop for portrait / odd-shaped pictures), and send them over the USB cable.

Setup (once):   pip install pillow numpy
Keep this file in the same folder as c710_display.py.

Photos for the photo frame (any JPG, PNG, GIF, BMP, WEBP; phone photos are rotated correctly):
    python c710_photos.py "C:\\Users\\you\\Pictures\\Holiday"
    python c710_photos.py photo1.jpg photo2.png "C:\\more photos"
They are shown in the order of their file names. Name them 01, 02, 03... to make a sequence.

Replace what is on the C710 first:      add  --clear
Only convert, don't send (to copy by SD card):   add  --no-send   (files go to ./c710_frame)
Look of pictures that are not 4:3:      --style blur (default) | bars | fill | stretch

Wallpapers:
    python c710_photos.py --wallpaper clock "my_wallpaper.png"     background of the Clock screen
    python c710_photos.py --wallpaper menu  "my_wallpaper.png"     background behind the tiles
(Restart the launcher afterwards: tap Desktop and soft reset, or just reset the C710.)
"""
import argparse
import os
import re
import sys
import time

from PIL import Image, ImageEnhance, ImageFilter, ImageOps

W, H = 320, 240
EXTS = (".jpg", ".jpeg", ".png", ".gif", ".bmp", ".webp", ".tif", ".tiff")
CARD = "\\Storage Card"


def natural_key(s):
    return [int(t) if t.isdigit() else t.lower() for t in re.split(r"(\d+)", s)]


def crop_to_fill(img):
    iw, ih = img.size
    if iw * H > ih * W:
        nw = ih * W // H
        x = (iw - nw) // 2
        return img.crop((x, 0, x + nw, ih))
    nh = iw * H // W
    y = (ih - nh) // 2
    return img.crop((0, y, iw, y + nh))


def fit_photo(img, style):
    """Any picture -> exactly 320x240."""
    img = ImageOps.exif_transpose(img).convert("RGB")
    if style == "stretch":
        return img.resize((W, H), Image.LANCZOS)
    if style == "fill":
        return crop_to_fill(img).resize((W, H), Image.LANCZOS)
    scale = min(W / img.width, H / img.height)
    nw, nh = max(1, round(img.width * scale)), max(1, round(img.height * scale))
    small = img.resize((nw, nh), Image.LANCZOS)
    if style == "blur" and (nw != W or nh != H):
        bg = crop_to_fill(img).resize((40, 30), Image.BOX)
        bg = bg.resize((W, H), Image.BILINEAR).filter(ImageFilter.GaussianBlur(6))
        canvas = ImageEnhance.Brightness(bg).enhance(0.6)
    else:
        canvas = Image.new("RGB", (W, H), (0, 0, 0))
    canvas.paste(small, ((W - nw) // 2, (H - nh) // 2))
    return canvas


def collect(paths):
    files = []
    for p in paths:
        if os.path.isdir(p):
            for root, _dirs, names in os.walk(p):
                for n in names:
                    if n.lower().endswith(EXTS):
                        files.append(os.path.join(root, n))
        elif os.path.isfile(p) and p.lower().endswith(EXTS):
            files.append(p)
        else:
            print("Skipping (not a picture or folder): %s" % p)
    files.sort(key=lambda f: natural_key(os.path.basename(f)))
    return files


def safe_name(path, number):
    base = os.path.splitext(os.path.basename(path))[0]
    base = re.sub(r"[^A-Za-z0-9_-]+", "_", base).strip("_")[:36] or "photo"
    return "%03d_%s.bmp" % (number, base)


def connect():
    from c710_display import Device, fatal
    dev = Device()
    print("Connecting to the C710 (WMDC must say Connected)...")
    for _ in range(20):
        if dev.connect():
            return dev
        print("  not connected yet - tap the ActiveSync tile on the C710")
        time.sleep(2)
    fatal("Could not connect. Check that WMDC says Connected.")


def send(dev, local, remote):
    with open(local, "rb") as f:
        data = f.read()
    return dev.write_file(remote, data)


def main():
    ap = argparse.ArgumentParser(description="Photos and wallpapers for the Mio C710")
    ap.add_argument("paths", nargs="+", help="pictures and/or folders")
    ap.add_argument("--style", default="blur", choices=["blur", "bars", "fill", "stretch"])
    ap.add_argument("--clear", action="store_true", help="delete the pictures already in the C710's Frame folder first")
    ap.add_argument("--no-send", action="store_true", help="only convert (to ./c710_frame)")
    ap.add_argument("--wallpaper", choices=["clock", "menu"], help="make a wallpaper instead of photo-frame pictures")
    ap.add_argument("--out", default="c710_frame", help="folder for the converted files")
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)

    if args.wallpaper:
        src = args.paths[0]
        img = Image.open(src)
        # wallpapers fill the whole screen; a nearly-4:3 picture is just stretched
        ratio = img.width / img.height
        style = "stretch" if abs(ratio - 4 / 3) < 0.03 else "fill"
        out = fit_photo(img, style)
        name = "clock_bg.bmp" if args.wallpaper == "clock" else "menu_bg.bmp"
        local = os.path.join(args.out, name)
        out.save(local, "BMP")
        print("Made %s (%s)." % (local, "stretched" if style == "stretch" else "cropped to 4:3"))
        if args.no_send:
            print("Copy it to the root of the SD card.")
            return
        dev = connect()
        try:
            ok = send(dev, local, CARD + "\\" + name)
        finally:
            dev.close()
        print("Sent. Restart the launcher to see it." if ok else "Sending failed.")
        return

    files = collect(args.paths)
    if not files:
        sys.exit("No pictures found.")
    print("%d pictures to convert." % len(files))
    outs = []
    for i, f in enumerate(files, 1):
        try:
            img = Image.open(f)
            img.load()
        except Exception as e:                      # damaged or unsupported picture
            print("  skipped %s (%s)" % (os.path.basename(f), e))
            continue
        local = os.path.join(args.out, safe_name(f, i))
        fit_photo(img, args.style).save(local, "BMP")
        outs.append(local)
        print("  %3d/%d  %s" % (i, len(files), os.path.basename(f)))
    if args.no_send:
        print("Done. The converted pictures are in %s - copy them to \\Storage Card\\Frame on the SD card." % args.out)
        return

    dev = connect()
    try:
        folder = CARD + "\\Frame"
        dev.mkdir(folder)
        if args.clear:
            old = dev.listdir(folder + "\\*.bmp")
            print("Removing %d old pictures from the C710..." % len(old))
            for n in old:
                dev.delete(folder + "\\" + n)
        t0 = time.time()
        for i, local in enumerate(outs, 1):
            ok = send(dev, local, folder + "\\" + os.path.basename(local))
            print("  sent %d/%d  %s%s" % (i, len(outs), os.path.basename(local), "" if ok else "   FAILED"))
        print("Done in %d seconds. Open Photos on the C710." % (time.time() - t0))
    finally:
        dev.close()


if __name__ == "__main__":
    main()
