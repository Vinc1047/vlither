#ifndef SNAKE_H
#define SNAKE_H

#include "body_part.h"
#include "gpt.h"
#include <stdint.h>

// The points of a snake tag's rope (NTL MOD has 10).
#define TAG_ROPE_POINTS 10

typedef struct snake {
  int id;
  // Observer-local lifetime slot; never used as an account/name identity.
  uint32_t observer_life;
  bool observer_life_cached;
  int cv;
  int fpos;
  int ftg;
  int fapos;
  int fatg;
  int flpos;
  int fltg;
  int sct;
  int cusk_len;
  // The NTL MOD tag the snake's skin data names (see ui_ntl_tag_pixels), -1 for none.
  int ntl_tag;
  int dir;
  int rsc;
  int iiv;
  int edir;

  float xx;
  float yy;
  float chl;
  float tsp;
  float sfr;
  float sc;
  float ssp;
  float fsp;
  float msp;
  float fx;
  float fy;
  float fa;
  float ehang;
  float wehang;
  float ang;
  float eang;
  float wang;
  float spang;
  float rex;
  float rey;
  float sp;
  float fl;
  float tl;
  float cfl;
  float scang;
  float dead_amt;
  float alive_amt;
  float msl;
  float fam;
  float wsep;
  float sep;
  float fchl;
  
  float fxs[GD_EEZ];
  float fys[GD_EEZ];
  float fchls[GD_EEZ];
  float fas[GD_AFC];
  float fls[GD_EEZ];

  uint8_t accessory;
  uint8_t cusk_data[MAX_SKIN_CODE_LEN];
  char nk[MAX_NICKNAME_LEN + 1];

  bool cusk;
  bool dead;
  bool fake_bot_detected;
  // Seen boosting at least once (oef): one of the signs that tell a real player from a server bot (snake_is_bot).
  bool boost_seen;
  // The mouth: whether the snake has eaten yet, and the frames (in vfr) since food last went into it.
  bool local_dormant; // Local world: coarse simulation beyond the visible sectors.
  bool mouth_ate;
  float mouth_since;
  // Emotions: whether a larger snake's head is close (found in oef), and the eyebrows as they are now,
  // moved a little each frame towards what the snake feels (see redraw): how far they slant (1 angry,
  // -1 worried), how far they are raised and how far they arch, and whether they were set once.
  bool threatened;
  bool brows_set;
  float brow_slant, brow_lift, brow_arch;
  float brow_skew; // one brow up and the other down: the smug look
  // Kills, as the server tells them (callback.c): how many it has, whether one was made in sight, and the
  // frames (in vfr) since the last. kills_known: a count was heard, so a higher one is a new kill.
  int kills_count;
  bool kills_known, kill_shown;
  float kill_since;
  // Limbs: where each hand (left, right) is while the snake eats, ahead of the head's middle and out from
  // it in body widths (see limb_arms in redraw.c).
  float hand_at[2][2];
  bool hands_set;
  // Limbs: how far through their stride the legs are. Gore: whether the snake's death was noted yet.
  float limb_phase;
  bool gore_marked;
  // Its tag's rope, NTL MOD's way (redraw.c): TAG_ROPE_POINTS points from the knot behind the head (world
  // units), their speeds, the same points eased for drawing, the picture's turn, and the time not yet stepped.
  float tag_rope_x[TAG_ROPE_POINTS], tag_rope_y[TAG_ROPE_POINTS], tag_rope_vx[TAG_ROPE_POINTS], tag_rope_vy[TAG_ROPE_POINTS];
  float tag_shown_x[TAG_ROPE_POINTS], tag_shown_y[TAG_ROPE_POINTS], tag_picture_turn, tag_rope_time;
  bool tag_rope_set;
  // vlither-observer: its death was counted in the sightings (observer/main.c).
  bool death_counted;

  body_part* pts;
  gpt* gptz;
} snake;

#endif