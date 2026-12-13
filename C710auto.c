/* C710auto.c -- Mio DigiWalker C710 launcher unity-build entry point.
 * The complete, unmodified functional source is maintained in launcher/*.c.
 * This one translation-unit build preserves static function visibility,
 * forward declarations, hardware APIs, binary behavior and CE 4.2 ABI.
 * Do not compile the modules independently; see launcher/README.md.
 * The original 36-section source can be reconstructed by
 *   python Tools/launcher_source.py --assemble
 * Use:  python Tools/c710_verify.py  before building.
 */
#include "launcher/00_core.c"
#include "launcher/10_graphics.c"
#include "launcher/20_settings_tiles.c"
#include "launcher/30_programs.c"
#include "launcher/40_media.c"
#include "launcher/50_interaction.c"
#include "launcher/60_themes.c"
#include "launcher/70_home_ui.c"
#include "launcher/80_services.c"
#include "launcher/90_runtime.c"
