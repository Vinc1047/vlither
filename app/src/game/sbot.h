#ifndef SBOT_H
#define SBOT_H

#include <thermite.h>

// Implementation of Saya's bot: https://github.com/saya-0x0efe/Slither.io-bot
// Courtesy of Claude and NumerOus
// Note: This has not been tested extensively.

typedef struct sbot {
  struct {
    float xm;
    float ym;
    bool accel;
  } output;
  // The trained AI (ai_training.c) steers through output while AI Controlled.
  bool ai_steering;
} sbot;

void sbot_init(tenv* env);
void sbot_go(tenv* env);
void sbot_destroy(tenv* env);
// The same bot for another snake (Singleplayer): one state per snake, steering it by angle and boost.
void* sbot_state_create(void);
void sbot_state_reset(void* state, float goal_x, float goal_y);
void sbot_drive(tenv* env, void* state, int id, float x, float y, float* angle, bool* accel);
// Observer-only opt-in: coil at target, feed at 2k, regain the full pre-shrink score.
void sbot_circle_rule(bool on);
// True while the rule has the snake feeding instead of circling.
bool sbot_roaming(void);
bool sbot_circling(void);

#endif
