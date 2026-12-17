![Mio DigiWalker C710 Custom Windows Launcher](MioPresentation.png)

# Mitac Mio DigiWalker C710 — Multi-Theme Windows Desktop Launcher (`C710_Windows_Launcher`)

A lightweight, native Win32/GDI desktop shell built in pure C for the **Mitac Mio DigiWalker C710** GPS PNA (Windows CE .NET 4.2, 394 MHz Samsung S3C2440 ARM9 CPU, 320×240 4:3 QVGA display, 64 MB volatile RAM).

---

## Key Features & Capabilities

### 1. Six Switchable Desktop Themes (Built-In + Full Skin Overrides)
Switch themes on the fly via the Start Menu (`Theme Selector`) or hardware shortcut keys (`1`–`6` / `F1` / `F4`), with automatic persistence to `launcher.ini`:
- **Windows XP (`XP`):** Classic Luna blue taskbar, green `start` button, Bliss-inspired fallback wallpaper, and cascading Start Menu.
- **Windows 7 (`Win7`):** Aero glass palette, glowing Start Orb, and pinned taskbar app strip.
- **Windows 8 (`Win8`):** Top bar with horizontally scrollable Metro Live Tiles (`Start Grid`).
- **Windows 11 (`Win11`):** Centered Fluent taskbar dock (`Fluent Dock`) with rounded window frames.
- **One UI 9 Concept (`OneUI9`):** Modern rounded dock and card styling tailored for 320×240 touchscreens.
- **The Sims 4 (`Sims`):** Plumbob animated Start button, interactive Sim avatar switcher (`avatar_*.bmp`), selectable moodlets (`Flirty`, `Inspired`, `Confident`, `Playful`, `Energized`), ambient particle effects, and theme sound effects (`Sounds\*.wav`).

### 2. 100% Skin-Overridable Bitmap Engine (`16-bit R5 G6 B5` + `#FF00FF` Color Key)
- Every visual element (`wallpaper.bmp`, `taskbar.bmp`, `start_btn.bmp`, `menu_panel.bmp`, `win_titlebar.bmp`, `win_frame.bmp`, `btn_close/min/max.bmp`, and custom app icons under `Themes\<Theme>\Icons\*.bmp`) can be customized using **16-bit R5 G6 B5 BMP** assets with `#FF00FF` magenta transparency (`TransparentImage`).
- Multi-wallpaper cycling (`wallpaper*.bmp`) and realistic multi-stop GDI gradient fallbacks ensure the launcher looks crisp even without external theme packs.

### 3. Stylus- & Finger-Friendly Touch UI + Draggable Windows
- **Cascading Start Menu & Sub-Menus:** Supports up to **8 primary desktop/menu slots** per theme, each capable of holding up to **8 nested sub-menu items** (`[XP]`, `[Win7]`, `[Win8]`, `[Win11]`, `[OneUI9]`, `[Sims]`, or `[All]` in `launcher.ini`).
- **Draggable, Minimizable & Maximizable Modal Windows:** Built-in themed windows for **Theme Selector**, **Display & Grid Settings** (`85% / 100% / 125%` UI scale, `18–28 px` taskbar height, `16 / 24 / 32 px` icon sizes, animation quality presets), **App Drawer**, **Storage Browser**, and **System & Battery Status**.
- **System Tray:** Live clock, battery percentage readout (`GetSystemPowerStatusEx`), and one-tap audio mute toggle.

### 4. Zero-Bloat Memory Management (`64 MB` RAM Safe)
- Written in pure C (`C89/C99`) with zero C++ runtime or `.NET Compact Framework` overhead.
- Automatically unloads cached theme bitmaps (`FreeThemeBitmaps`) before launching external WinCE executables (`CorePlayer`, `TCPMP`, `Total Commander`, `PocketArtist`, `Explorer`) so maximum RAM is freed for heavy media and navigation apps, then cleanly reloads the skin upon exit.

---

## SD Card Folder Layout (`\Storage Card\`)

```text
\Storage Card\
├── C710_Windows_Launcher.exe      # Compiled ARMv4 WinCE 4.2 executable
├── launcher.ini                   # Theme, UI scale, taskbar height, and app slot definitions
└── Themes\
    ├── XP\                        # wallpaper*.bmp, taskbar.bmp, Icons\*.bmp
    ├── Win7\
    ├── Win8\
    ├── Win11\
    ├── OneUI9\
    └── Sims\                      # Includes avatar_*.bmp and Sounds\*.wav
```

---

## Configuration (`launcher.ini`)

Customize global behavior under `[settings]` and assign apps across all themes under `[All]` (or per theme under `[XP]`, `[Win7]`, `[Win8]`, `[Win11]`, `[OneUI9]`, `[Sims]`):

```ini
[settings]
theme = win11
ui_scale = 100
taskbar_height = 21
icon_size = 24
font_name = Tahoma
font_size = 8
quality_level = 1
sound_enabled = 1

[All]
item2_label = Media Player
item2_exe = \Storage Card\Media Player\player.exe
item2_icon = player

item5_label = Files
item5_exe = \Storage Card\SysTools\Total Commander\cecmd.exe
item5_icon = files
```

---

## Building From Source

This repository includes an automated GitHub Actions workflow (`.github/workflows/build.yml`) using **CeGCC (`arm-mingw32ce-gcc`)** that compiles `C710_Windows_Launcher.c` alongside `C710_Windows_Launcher.rc` / `C710_Windows_Launcher.ico` into a stripped, static-linked Windows CE 4.2 ARM executable (`C710_Windows_Launcher.exe`).
[README.md](https://github.com/user-attachments/files/36472574/README.md)
