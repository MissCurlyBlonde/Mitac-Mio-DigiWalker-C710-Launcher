# Modular Mio DigiWalker C710 launcher

This is a **compatibility-preserving unity-source split** of the original
291,788-byte `C710auto.c`: ten smaller `.c` source fragments are included
in exact original order by the short root `C710auto.c`.

| Module | Original sections | Responsibility |
| --- | --- | --- |
| `00_core.c` | Definitions, 01-04 | State, helpers, picture tools, pure theme parser and seconds bar |
| `10_graphics.c` | 05-06 | GDI graphics primitives and vector icons |
| `20_settings_tiles.c` | 07-09 | Settings, tile discovery, tile grid |
| `30_programs.c` | 10-12 | App launch, ActiveSync, keys, floating Home |
| `40_media.c` | 13-15 | Photo frame, PC mirror, videos, key tester |
| `50_interaction.c` | 16-17 | Theme/settings interaction and screen actions |
| `60_themes.c` | 18-23 | Backgrounds, PNG themes, old themes, chrome |
| `70_home_ui.c` | 24-28 | Widgets, historical Atelier code, clock, render |
| `80_services.c` | 29-32 | Launcher updates, touches, screenshots, PC info |
| `90_runtime.c` | 33-36 | Timers, WndProc, fonts, WinMain |

## Build and verification

Run in the repository root:

```sh
python Tools/launcher_source.py --check
python Tools/c710_verify.py
python Tools/bar_test.py
arm-mingw32ce-gcc -O2 -I. -static-libgcc -o C710auto.exe C710auto.c
```

The root `C710auto.c` remains the only launcher compilation target;
`launcher/*.c` must **not** be compiled independently. All existing
internal `static` functions, global state, definitions and forward
declarations retain their original scope because C compiles the ordered
fragments as **one translation unit**. This is deliberately not yet a
separate-object-file refactor.

To reconstruct the historical standalone full source for inspection, run
`python Tools/launcher_source.py --assemble`. The output is stored under
`_build/`, not the repository root, so the existing wildcard workflow
does not accidentally build an extra executable.

All original 36 sections, 299 function definitions, test block markers,
artwork coordinates, persistence behavior and WinMain code are preserved.
The original modules concatenate **byte-for-byte** to the old launcher.
The existing verifier expands the fragments before checking the baseline.

This staged approach avoids introducing cross-translation-unit ABI and
linker risks on Windows CE .NET 4.2. Keep the last known-good executable
and test the result on the actual device before merging.
