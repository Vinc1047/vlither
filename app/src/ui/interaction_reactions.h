/*
 * File:   app/src/ui/interaction_reactions.h
 * Author: Vinc1047
 * Added:  2026-12-01
 * Last Edited by: Vinc1047 [2026-12-01]
 *
 * Notes:
 *  - Reaction IDs are sent to other clients. Append choices to preserve IDs.
 */

#ifndef UI_INTERACTION_REACTIONS_H
#define UI_INTERACTION_REACTIONS_H

#include <stdint.h>
#include "../game/user_settings.h"

// Entry zero is an empty slot.
static const uint32_t interaction_emoji[] = {
  0, 0x1f602, 0x1f621, 0x1f622, 0x1f4a9, 0x1f4a6, 0x1f60e, 0x2764, 0x1f525, 0x1f44d, 0x1f631,
  0x1f923, 0x1f62d, 0x1f914, 0x1f60d, 0x1f609, 0x1f92f, 0x1f608, 0x1f480, 0x1f47b, 0x1f916,
  0x1f921, 0x1f44e, 0x1f44f, 0x1f64c, 0x1f64f, 0x1f4af, 0x1f389, 0x1f3c6, 0x1f40d, 0x2728,
  0x1f634, 0x1f644,
};
_Static_assert(sizeof(interaction_emoji) / sizeof(interaction_emoji[0]) == INTERACTION_REACTIONS + 1,
               "Interaction reaction count");

static inline int interaction_slot_key(int slot) { return (slot + 1) % INTERACTION_SLOTS; }

#endif
