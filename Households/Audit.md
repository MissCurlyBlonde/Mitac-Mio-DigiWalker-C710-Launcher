# C710 Households · Release notes

This is a Windows CE game build for the Mio C710. The release includes the game, its offline art workshop, the standalone source, PC utilities and the checked captures. The performance films use scripted taps on the host build. They show the game renderer at a requested cadence of 20 Hz. They cannot establish frame rate, battery use, load time or SD latency on a physical Mio.

## Finding and correcting the arm fault

For actions with hand goals, the earlier bake solved the elbow but rotated the upper arm along a leftover running direction. The two bone endpoints disagreed. Blended skin weights then stretched the mesh across the gap. This was especially visible during the double flex, the overhead press, and the lift from a seated position.

Both segments now use their solved endpoints, with the forearm rotation relative to the upper arm. Each bake checks shoulder-to-elbow and elbow-to-wrist endpoint error below one millionth of a model unit. Both rotations must preserve orientation. The rig normalizes the source mesh weights, restores elbow volume during flexion, shapes the taper along the forearm and keeps wrist and hand coordinates together. The overhead press has more headroom. The deadlift fingers pass in front of the bar. Equipment is composed at the projected hand sockets. The clothes use moving garment coordinates for the cross, jacket, apron and other details.

See Arms.png for eight samples each of the overhead press, row, pulldown, treadmill and flex. Gym.png and Day.png cover the full move picker. The runtime keeps the illustrated head, wardrobe and neutral standing artwork. Posed bodies use an offline skinned mesh and an action-specific projection. Props, faces, idle breathing, sleeping cutouts and the room effects use 2D layers. Some activities share a gesture or facing. The camera buttons provide all six wardrobe views. Picking an unsupported view during an action returns to idle.

## Implementation and screen changes

| Area | Types and identifiers | Visible change |
| --- | --- | --- |
| Cast and appearance | Actor, WardrobeCache, StudioView, PERSONAL_WORK, WEAR_JOCK, WEAR_SWIM, WEAR_WORK | CAS shows the two athletic cuts directly. Daily, sport and six work looks use the currently selected man. Appearance persists across saves. |
| Motion | ClipSpec, Hinge, BodyChain, Gesture, Pressed, PRESS_MOVE through HEADSET, ROAD_RUN, PICK_MOVE, REHEARSE | Motion Studio selects an action camera, synchronizes tags and supports hold and single stepping. Live workouts and jobs use the same tracks. |
| Tissue | Tissue, AxisQ8, Spring2, Material, TissueRow, FLEX_FAST, FLEX_BALANCED, FLEX_QUALITY | Shared hip, separate left and right responses and a two-pixel center transition. The seated and moving body stays whole. Impact, 50 ms, lift at 100 ms and settling can be checked in Studio. |
| Home and town | Space, Item, Venue, SCREEN_PLAY, MAP, BUILD, SHOP | 38 walkable rooms and venues with 69 indexed background plates, Paris Flat scene code, tier alternatives, prop ordering, contact shadows and seasonal effects. |
| Dining | Supper, DINING, TABLE_OPEN, TABLE_PERSON, TABLE_ALL, TABLE_SEATS, TABLE_ASK, TABLE_TOGETHER, TABLE_NEXT, TABLE_AUTO, TABLE_TOAST | A separate seated scene with six selectable chairs, three camera families, a front table layer and foreground chair backs. Men in an athletic base cut temporarily use daily clothes at supper. Shift and event memories inform the conversation. |
| Relationships | Game, Conversation, PairMemory, Moodlet, EM_*, MO_*, SK_* | The personal journal, mood and skill screens, social dialogue, chemistry and optional After Hours reflect recent choices and timed effects. |
| Stories | Outing, OUT_CIRCLE, OUT_SPOTTER, OUT_CEDAR, OUT_STAR, OUT_PATROL, CLUB_*, OUTINGS, STORYBOOK, JOURNAL | Our Nights has six personal invitations. Four venue stories use two possible keepsakes each. Friends can complete the stories. Club, date, recovery, holiday and career progress is saved. Sources.md lists the first-person accounts that informed the writing. |
| Storage and safety | Game, SAVES, OPTIONS, Capture | Two checksummed generations for Live and both manual slots. The new C710_Club_ prefix leaves older saves alone. The recording thread accepts one pending RGB565 sample. The foreground game hides the CE taskbar and restores it if it owned the change. |

## Build and verification

- **ARM920T** — arm-mingw32ce-gcc 9.3.0 with C99, O2, ARMv4T, ARM920T tuning, Unicode, static libgcc, Wall, Wextra and Werror. Zero warnings. The PE lists COREDLL.dll as its only static DLL import. Audio is optional. The game uses a 320 × 240 RGB565 GDI DIB and BitBlt with fallbacks for bottom-up and RGB555 displays.
- **Size** — 15,575,552 bytes on disk. PE SizeOfImage is 0xFB2000. BSS is 870,512 bytes. These figures do not measure free RAM. Each character has a cached 98 × 143 outfit. The engine decompresses one 17,792-byte pose tile into a shared buffer. The last decoded tile can be reused. No mesh, floating point skinning, full animation bank expansion or external artwork files are needed on the Mio.
- **Coverage** — 6 men × 48 tracks × 16 time samples gives 4,608 decodable poses. Reversible actions reuse positions on the return. There were at least 36 occupied pixels around each projected hand center in a 7 × 7 window. These checks complement the visual review and do not score aesthetics. The 384 paired treadmill comparisons held the silhouette and waistband constant between otherwise identical spring-on and spring-off renders. The 72 wardrobe combinations passed four impact transitions each.
- **Play and persistence** — GCC host checks with address, bounds and undefined-behavior sanitizers covered 65,000 simulation ticks, 6,000 random taps, 96 prop bounds, 12 seat captures, 36 dinner assignments, 87 directed chats, 78 event paths, 48 personal story paths, 32 venue branches, six career ladders, both holiday and pub campaigns and interrupted save recovery. Some suites overlap. See finalQA.log for individual results.
- **Capture** — one 153,604-byte record every 250 ms targets about 35.2 MiB per minute. A busy writer skips a slot. The 15-minute limit is about 527.4 MiB. The packaged PC tool converted the test clip with a skipped slot into a one-second, eight-frame, 960 × 720 H.264 file. Blending can show double edges on quick gestures. The SD ERROR text at the end of the log comes from the deliberate missing-card test.
- **Reproduction** — the workshop rebuilt the exact standalone source and a clean CE cross-compile produced identical game and storage diagnostic binaries. The tests use Windows API stubs on Linux and a separate threaded recorder test. Physical CE startup, taskbar behavior, touch accuracy and sustained speed on the C710 still need a device run.

The ZIP contains arm.log, finalQA.log, clean.log, coverage.log and the image sheets in Proof. The desktop videos are available beside the ZIP on GitHub.
