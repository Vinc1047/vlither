// AI Training (see AI_TRAINING.md in the repository root): with "Enable AI Training" on, the player's own games are
// recorded ten times a second, kept or discarded with a style label when they end, and a small network is trained
// on them inside the game (Debug Menu -> Experiments). "AI Controlled", a play mode shown while it is on, lets that
// network steer the player's snake. Recordings and the model stay in app/res/user/training/ and are never shipped.
//
// Only loop.c, the title screen, the Debug Menu, the overlay and Social call in here: the observer builds oef.c,
// input.c and callback.c without this file, so those only read gdata->bot.ai_steering.
#ifndef AI_TRAINING_H
#define AI_TRAINING_H

#include "../user.h"

#define AI_STYLES 5
// The labels, in the recordings' order: Ranker, Attacker, Defender, Defense + Offense mix, Mix of all.
const char* ai_style_key(int style);

// loop.c: before input, snapshot observations or steer AI; after input, record its human action.
void ai_training_frame(tenv* env);
void ai_training_after_input(tenv* env);
// loop.c: the game's connection closed (before game_data_reset). leaving: back to the menu, not a restart.
void ai_training_game_end(tenv* env, bool leaving);
// loop.c: an instant restart after a death waits while a recorded game asks to be kept or discarded.
bool ai_training_hold_restart(void);

// Main UI root, every frame after post-game windows: the Keep / Discard modal and its cleanup.
void ai_training_prompt(tenv* env);
// Debug Menu, Experiments tab: what is recorded, Train now, the model.
void ai_training_panel(tenv* env);
// Whether the panel has an option the player has never clicked (the parents' New bubble).
bool ai_training_has_new(tenv* env);

// AI Controlled: a trained model is there to play with.
bool ai_model_ready(void);
// start_game: whether this game (and its restarts) is AI Controlled, and in which style.
void ai_control_arm(bool on, int style);
// While AI Controlled steers the snake (Social reports it as aiControlled).
bool ai_control_steering(void);
// In game, while AI Controlled: the button that switches the style.
void ai_training_style_button(tenv* env);

#endif
