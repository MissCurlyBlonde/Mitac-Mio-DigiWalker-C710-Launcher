MIO C710 LAUNCHER - QUICK REFERENCE
=========================================

GITHUB (one-time change, then never rename anything again)
  Repository files:   C710auto.c  C710auto.rc  C710auto.ico        the launcher (+ its icon)
                      C710view.c  C710view.rc  C710view.ico        the picture viewer (+ its icon)
                      .github/workflows/build.yml                  replace its text with the new build.yml
  Every .c file is built into an .exe with the SAME name; download C710auto.exe and C710view.exe from
  the "C710-programs" download at the bottom of the Actions run.

ON THE SD CARD (root, \Storage Card)  -or-  C710view.exe may live in My Flash Disk instead
  C710auto.exe        the launcher (starts by itself at boot)
  C710view.exe        picture viewer; the launcher makes it the default for .bmp files
  launcher.txt        optional settings and your own tiles (everything is commented inside)
  Frame\*.bmp         pictures for the Photos tile
  Important programs\ PocketArtist.exe, Solitaire2.exe, PrintScreen.exe, ITaskMgr.exe + their DLLs/INI
                      (found on the SD card OR in \My Flash Disk\Important programs)

THE TILES (swipe sideways; first screen = the ones you reach for most)
  Home page           clock + date, weather, battery, SD card space, memory
  Screen 1            Photos  Videos  Music  Paint  Solitaire  Screenshot
  Screen 2            Tasks  Files  Clock  PC screen  Set time  ActiveSync
  Screen 3            Taskbar  Desktop  Buttons  Themes
  Screenshot          starts PrintScreen.exe: it photographs the screen 3 seconds later and saves a .bmp
                      in the device's \Temp folder. Tap a .bmp in the file manager to view it.

TAP TO REFRESH (Home page)
  Battery / SD card / Memory   tap the card: it is read again right now and a note shows the numbers.
  Weather                      tap it: the launcher asks the PC for fresh weather (c710_sync.py must be
                               running); "Weather updated" appears when the PC answers.

THE BATTERY
  The Mio battery driver only reports 100 / 75 / 50 / 25 ... in steps of 25%. The launcher shows exactly
  what the driver says and writes how long each step lasted to launcher_log.txt ("battery: 75% -> 50%
  after 41 min"), so a finer estimate can be built from your own device's data.

ON THE PC  (keep all .py files in one folder; Windows Mobile Device Center must say Connected)
  One-time setup:     pip install mss pillow numpy lz4
  PC screen:          python c710_display.py            (tap the PC screen tile first)
  Clock + weather:    python c710_sync.py               (leave it running while the C710 is connected)
                      python c710_sync.py --test        (shows what would be sent)
                      python c710_sync.py --lat 45.64 --lon 25.59  
  Photos:             python c710_photos.py "C:\Pictures\Holiday" --clear
  Update launcher:    python c710_push.py C710auto.exe

WHICH TEXT FILES ON THE SD CARD
  KEEP     launcher.txt (settings), launcher_theme.txt (chosen theme), launcher_clock.txt (clock position),
           launcher_key.txt (the hardware button you taught it), launcher_time.txt (last known time, used
           after the C710 loses its clock), regis.rbk (your registry backup)
  SAFE TO DELETE  launcher_log.txt (rebuilds itself, capped at 64 KB), c710info.txt (a leftover copy of the
           PC feed; the real one lives in \Temp and is deleted by the launcher), display_*.bmp (screenshots),
           clock.html, C710_README.txt (keep a copy on the PC)
  Deleting a launcher_*.txt file only resets that one setting.

TIPS
  * Home button: appears over other programs. Drag it anywhere.
  * Photo slideshow speed: @framesecs=10 or @framems=500 in launcher.txt.
  * Connection drops: run c710_display.py from a terminal opened as Administrator, and set Windows USB
    selective suspend to Disabled in Power Options.
  * If a new launcher ever misbehaves: C710auto.old on the card is the previous version.


## Modular main launcher (14 Dec 2026)

The main `C710auto.exe` program is now maintained as ten ordered C fragments
in [launcher/README.md](launcher/README.md). `C710auto.c` remains the one
CeGCC entry point so existing code, static symbols and device behavior stay
unchanged. The active GitHub workflow verifies the reconstructed source and
the original function baseline before compiling all original executables.
