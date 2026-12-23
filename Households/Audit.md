# C710 Households • engineering notes

## Evidence and scope

The test package supplied an 8 fps 960 × 720 H.264 recording lasting 13.125 seconds and a 30 fps 962 × 772 H.264 desktop recording lasting 34.9 seconds. Both were sampled. The live kitchen showed scale drift and older characters. The desktop clip showed the separate studio rig. The new renderer uses one cast in live play, CAS and the studio. The text references came from the matching filenames in Project Progress. No recordings or device identifiers are included here.

The test target is an ARM920T Windows CE 4.2 Mio. The build targets ARMv4T using CeGCC and imports COREDLL.dll. It includes a household loop and playable locations. It has not been run on this particular physical unit. Its local verification is a host harness calling the actual C rendering, state, window and input logic, plus cross-compilation and inspection of the ARM output.

## Hardware checks

* The device dossier captured 50,744 KiB of physical RAM, 34,824 KiB free and 29,888 KiB free in a 32 MiB address space. These were point-in-time figures. The game PE image spans 12,267,520 bytes including static arrays. The graphics driver allocates additional DIB memory. A module's mapped size and resident RAM can differ considerably.
* 394 MHz is the supplied nominal value. The dossier's PLL-derived figure assumes an input clock. That same report predicts a 34 MHz USB clock despite working USB. A register snapshot without the verified reference crystal cannot establish the running clock. No tuning depends on that estimate.
* 30 × 1.4681 equals 44.043 decoded frames per second for that specific CorePlayer benchmark. 1.94 Mbit/s is about 242,500 bytes/s in decimal units. Neither number establishes a general SD, GDI, USB or game limit. Playback uses a compressed bitstream and different rendering paths. A 20 Hz timer allows 50 ms for work. Windows CE can coalesce delayed timer messages. The on-device meter counts newly rendered live frames. Slower devices can advance simulation more slowly. No hardware FPS is guaranteed.
* A packed 320 × 240 × 16-bit image is 153,600 bytes. Each row is 640 bytes and already DWORD aligned. One complete image copy at 20 Hz moves 3,072,000 bytes/s of payload. A DIB transfer, presentation, alpha blends, reads and driver traffic cost more. The renderer caches light plates and unchanged actor poses. Display setup probes RGB565, then supports bottom-up and RGB555 fallbacks with GDI. No raw display address is used.
* Recording targets 4 samples/s on a lower-priority writer. One static pending slot prevents unbounded queue growth. At 153,604 bytes per indexed sample, peak payload is 614,416 bytes/s, 35.16 MiB/minute. A 15 minute clip is capped at 552,974,420 bytes including its 20-byte header. Keep more than 530 MiB free. A shared SD controller can still cause latency. Full or unavailable media can stop a clip. The PC converter holds missed slots, inserts 50/50 blends, repeats the last frame and encodes an 8 fps, 960 × 720 H.264 MP4 with 4:2:0 color. Blending can ghost. It cannot reconstruct missing motion. H.264 encoding uses libx264 on the PC. No AV1 or GPU is required.
* The companion uses RAPI when available or a local SD snapshot. The PC address 169.254.2.2 alone does not establish a working socket route. No service is exposed on that interface. Weather is an opt-in snapshot from [Open-Meteo](https://open-meteo.com/). Seasons follow northern meteorological months. Bluetooth, TMC, GPS wake, unverified backlight control and GPIO writes are excluded. They require device-specific drivers and are unnecessary to launch or save the game. The storage utility measures observed user-mode operations.

## World and motion

38 destinations use 36 background plates and separately placed props. Each floor has six columns and six depth bands. The plate compiler aligns the interior back-wall ground contact to y = 141. The perspective grid uses a horizon near y = 101. At depth row r the edge is at 101 + floor(400 / (10 − r)). Local scale is approximately (edge − 101) / 1.25 pixels per metre. The 48 px/m prop catalog uses 0° and ±68° views. The 65 cm stove is 32 pixels across before room scaling. At its default rear edge y = 145, it is about 23 pixels wide and 34 pixels tall next to a roughly 63 pixel standing adult. Physical dimensions are design references. Prepainted objects, actor contacts and the projected side profiles are approximate. Furnishings painted into venue backdrops are fixed.

The rig has 15 segments, a continuous pelvis and independent arm and leg chains. Five source views plus selective mirroring produce six studio views. The side profile reuses a shaded copy of the visible limbs for the far side. In-game actions share 20 animation sequences. An integer spring hierarchy drives chest, midsection, shared hip and two blended local responses. Fast mode bypasses the spring solver. The wardrobe uses authored palettes and silhouettes with separate kit, brief and towel variants. This release offers presets and does not include freehand clothing design.

## Verification and reproducibility

See QA.txt for the ARM build and tests. The host checks include all room layouts, interaction sequences, setting persistence and reset, corrupt-save fallback, cancellation on pen drift, hardware exit keys, bottom-up and RGB555 paths, 65,000 simulation ticks, 6,000 randomized touch iterations, 202,752 pose combinations including idle phases, taskbar state restoration and recorder failure. Test cases do not establish native driver timing. The Windows 11 WMDC transport, physical audio, actual memory headroom and the storage utility require physical testing.

The demonstration MP4 is a scripted recording of the C renderer at its target cadence. It runs on the host computer. The game contains no pre-rendered video dependency.

## Christmas release

Six Keys to Christmas has six branching letters with two playable stages each. Each path uses the live movement system, including interruption and resumption. Matching an invitation uses the same navigation and social clocks as a regular date. Gift Match saves the best score and prize day. Its current board is temporary. Four career ranks per resident, daily invitations, letter progress and household perks live in the checksummed game state. This build starts a new household if no valid save matches this release.

The visual review covered stage positions, character lighting, animation, the native HUD, social screens, career and story screens, and the final sheet in Screens.png. At the lodge, default centers are x 48, 93, 142, 178, 227 and 272. Room edits trigger a new search for free positions. The internal articulated bodies have 48 by 66 source pixels. The wardrobe's magnified view shows softer fabric detail than the higher-resolution portrait art. Balanced and Quality use a bounded contrast pass on opaque pose interiors and directional edge lighting. Fast skips these effects. The three modes share the same 4-bit pixel coverage.

The host tests exercise all 64 choices of routes, all three endings, saves during both stages and the finale, cancellation, the 30 ordered invitation pairings, 18 party setups, promotion payouts and both permanent benefits. The cached-pose test compares 480 pairs of views and outfits and verifies identical alpha coverage. These are host observations. No speed measurement here is a physical-device result.

## Last Call at the Stag

This build uses a shared high-resolution RGB565 material chart for the face, clothing and exposed limbs. The original front and rear views in the supplied Cast.png artwork are registered to the existing joint map. Side and three-quarter views project material detail onto their own five-view silhouettes and use the matching profile art. The final sampler uses the same filter over the full body. The coarser 48 × 66 pose mask still controls coverage, soft tissue and hidden joint caps. A tight zoom can reveal this limit, particularly at bent joints and near the fingertips.

The pelvis is continuous. Its child chains follow the hip sockets. The spine carries the shoulders and neck. Overlapping caps, fixed-point joint matrices and precomputed foot targets keep the chains together. The exhaustive test checks the 14 joints in each pose before compositing, then checks the connected silhouette at two alpha thresholds. It measures geometry and color variation. Natural movement and likeness still require human judgment. Motion.png shows paired 1:1 crops from the prior release and this build, with the same pose settings.

At most one screen-sized actor pass per man is retained for reuse. Lighting, mirror, dimensions, clipping position, outfit, pose and brightness invalidate it. Active springs bypass the cache. It stores coverage separately, so a moving background remains visible. The added storage is about 312 KiB. The last executable has 1,060,260 bytes of BSS. This includes static buffers. No runtime image decoding, GPU or loose art files are required.

The household scheduler scores room objects by need, occupancy, travel, time, mood and preference. A room change transfers a character to its entry position. Local walking uses the six-by-six floor plan. Touching a skill row starts a practice session at an available object. Canceling early gives no training XP. Timed moodlets, pair history, skill XP, dialogue and chapter state use new C710_Stag save slots.

Two campaigns share the world. The tests enumerate all 64 main routes for each, plus Last Call's six optional event choices. Host touch tests cover every combination of three tones across three exchanges, interrupted and restored conversations, fast-forward reading pace, the practice screen, and cache comparisons against freshly drawn pixels.

## Renderer timing experiment

The host timing comparison used 500 frames per condition, three runs and the median per condition. Values below are CPU microseconds per frame, averaged over four rooms and three quality settings. The baseline uses the new material chart without the screen-sized cache. The test focuses on repeating idle and wash poses. It excludes device display transfers, audio, card I/O, and active spring bursts. It is a host optimization result only.

| Cast on screen | Before caching | With caching | CPU time saved |
| --- | ---: | ---: | ---: |
| 1 | 249.4 | 207.2 | 16.9% |
| 6 | 879.1 | 433.7 | 50.7% |
