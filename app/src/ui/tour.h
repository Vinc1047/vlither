#ifndef TOUR_H
#define TOUR_H

#include <stdbool.h>
#include "../user.h"

// Guided tours: a short introduction to a new or remodeled feature. The screen is greyed out and only the item
// the current step talks about stays bright (and usable); a box beside it says what it is, with an arrow to it,
// and Skip tutorial / Next sit at the bottom centre. Tours are independent of the "New" bubbles: neither clears
// the other.
//
// 1 while the tours are being checked: a tour starts every time its feature is opened. 0 when they are
// approved: once per player (its key is remembered with the seen settings, settings-seen.cfg).
#define TOUR_ALWAYS_SHOW 0

// One step. targets: the IDs (tour_target...) lit at once, NULL-ended; none for a centred card. action: the
// step waits for a click on its target, Next turning into Show me (the feature performs it, see tour_action).
typedef struct { const char* id; const char* title; const char* body; const char* targets[6]; bool action; } tour_step;

// Called on every frame the feature is on screen. The tour starts when the feature has just been opened
// (TOUR_ALWAYS_SHOW, or once per player) or after a replay was asked; while allowed is false (in a game, still
// signing in) it waits, and starts once allowed if the feature is still open. True while this tour runs.
bool tour_offer(const char* key, const tour_step* steps, int count, bool allowed);
// True while this tour shows the step step_id: the feature brings up what it talks about (a page, a tab).
bool tour_at(const char* key, const char* step_id);
// The same, but only on the first frame of that step: for bringing something up once, after which the lit
// items stay the player's to click.
bool tour_entered(const char* key, const char* step_id);
bool tour_running(const char* key);
// A part opened from the running tour (a window, a page, a tab) with a short tour of its own, called on every
// frame the part is on screen. It starts only when the player got there by clicking a lit item of the running
// tour's current step: on the part's first frame, or when opened (the caller's own "just got here", for a part
// that was already showing). That tour waits meanwhile, and goes on at the same step once this one is over or the
// player has left the part. True while this part's tour runs.
// wait_leave: the part is a window or screen of its own, closed by its feature when its tour ends with Done or
// Skip (tour_part_done), so the tour it came from goes on where the player left it.
bool tour_offer_sub(const char* key, const tour_step* steps, int count, bool opened, bool wait_leave);
// True once, right after the part's tour ended with Done or Skip: the feature closes the part.
bool tour_part_done(const char* key);
// True for a moment after the tour of a part of its own (wait_leave: a window, a screen) ended with Done or Skip:
// features close what the player opened from that
// part meanwhile (a clip playing, a profile, a chat), so only what the tour goes on with stays on screen.
bool tour_part_closed(void);
// Show me was pressed on the action step step_id: true once, for the feature to do what the click would.
bool tour_action(const char* key, const char* step_id);
// Asks for the tour to start the next time it is offered (the Help window's Guided Tours, which then opens the
// feature). Works for a part's tour too (tour_offer_sub), shown on its own. Meanwhile no other feature's tour
// starts by itself, so the feature it is in does not run its own tour first; the ask lapses after 3 seconds.
void tour_replay(const char* key);

// What a step can light, for this frame: the last item, a rectangle (screen pixels), or an area from
// tour_area_begin down to tour_area_end across the room left at its start. The same ID given again grows to
// hold both. Everything is clipped to the current window.
void tour_target(const char* id);
void tour_target_window(const char* id);
void tour_target_rect(const char* id, ImVec2 min, ImVec2 max);
void tour_area_begin(void);
void tour_area_end(const char* id);

// Right after igNewFrame, and just before igRender (drawn over everything) with the interface's fonts.
void tour_frame_begin(void);
void tour_frame_end(ImFont* font, ImFont* bold);

#endif
