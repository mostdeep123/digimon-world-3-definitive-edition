#include "../../src/fieldstg/fieldstg_ghost_state.h"

/*
 * Keep Local Ghost data outside the replaceable FIELDSTG overlay. The map
 * tracks and animation buffers must survive stage transitions and battles.
 */
static FieldstgGhostState fieldstg_ghost_persistent_state;

FieldstgGhostState *fieldstg_ghost_state_get(void) {
    return &fieldstg_ghost_persistent_state;
}
