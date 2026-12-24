# Paris Flat | Approval preview

Open **Alex.png** to compare the two cuts and the landing. **Views.png** shows both looks at each camera setting. **Enzo.png** is the lighting and contour reference. The Native folder contains unscaled 320 × 240 captures, with RGB565 expanded losslessly to standard PNG channels. All frames come from the isolated renderer.

### Motion check

The mint tick marks the resting hem. Positive displacement is up. The horizontal position is fixed in each sequence. Coordinates below are zero-based screen rows measured from the top.

| Character | Column | Rest | Impact | 50 ms | 100 ms | 150 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Enzo, B | 183 | 134 | 137 | 136 | 132 | 134 |
| Alex, A and B | 174 | 128 | 131 | 126 | 127 | 128 |

Enzo's 512 outer pixels remain identical at each of 16 samples from 0 to 750 ms. The reduced glow affects the window and curtain area only. His projected height is 138 px. Alex is 143 px, scaled from the cast heights of 182 and 188 cm.

Alex's two kits and six cameras passed 192 sampled frames. Only the interior chest and hip regions changed. The 1 px outline, waist and feet remained fixed. The 50 ms rebound is stronger for Alex and the 100 ms rebound is stronger for Enzo. Both return to the exact neutral image at 150 ms. In Alex's right three-quarter view the geometry is mirrored and the lighting remains oriented to the window.

### State and compiler scope

- The isolated renderer adds a preview-only ParisPreview struct holding the selected actor, kit, camera index and Tissue spring state. Switching selections resets the spring. No change to production Actor, Game, save format or gameplay enums. The desktop baker uses a private palette enum.
- Both preview characters share A / JOCK and B / SWIM labels. The active StudioView supplies both the camera text and the pose. NEUTRAL, COMPRESS and LIFT come directly from FlexVariant. The preview uses the existing six settings, including the mirrored right three-quarter angle. The full Wardrobe and Motion Studio screens still await integration.
- The standalone C file compiled to an ARMv4T object with arm-mingw32ce-gcc 9.3.0, ARM920T tuning, Unicode, _WIN32_WCE=0x0420, C99, -O2 and -Wall -Wextra -Werror. Zero warnings after removing an unused drawing helper. The host checks also passed AddressSanitizer and UndefinedBehaviorSanitizer. These are software-rendered captures. No new device test or performance measurement has been made.
- C710_Paris_Preview.c contains the standalone test renderer and embedded art. Its optional PROOF_CAPTURE desktop harness writes RGB565 data to a checks directory. The supplied Alex material compiler generates the two indexed kits if needed. No action is required to view the images.

This is an isolated rear-stance landing and wardrobe review. Enzo's approved reference is Look B in rear three-quarter view. The scope excludes locomotion, interaction poses, the four other characters and the full game build. The game source, executable and release archive remain unchanged.
