#include "hotkey_binding.h"
#include "../network/connection_policy.h"
#include "../network/server.h"
#include "input.h"
#include "../ui/settings.h"
#include "loop.h"

#include "../user.h"
#include "../ui/social_ui.h"
#include "../social/social_service.h"
#include "steering_adjustment.h"

// Reverse steering. A snake turns towards the point it is told, at its one turning speed and by the shorter
// way round. A point behind the head and a little to one side therefore means "turn that way as hard as you
// can"; told one side and then the other quickly enough, the turns cancel and the snake goes on forward,
// wiggling. Here the cursor stays in front, where the player wants to go, and the point told to the game is
// the cursor's mirrored through the head, pushed to one side and then the other in a steady rhythm. The rhythm
// leans to the side that brings the snake back to the cursor's direction, so it does not only wiggle in place.
// While the snake still has to turn towards the cursor it is steered as always; the wiggle starts once it
// heads close enough. xm, ym: the cursor from the head, replaced by the point to tell the game.
// The second pattern is a spin: the point circles the head in a few steps. For half the circle it is on one side
// of the snake and for the other half on the other, so again the turns cancel. Two things would still carry the
// snake off: a spin drags it a little the way it turns (while the point passes the side the snake is turning to,
// the snake chases it, and that half lasts longer), and the step straight behind pushes it away from the cursor
// as hard as the step straight ahead pulls it back. So the circle is uneven in time: slowest through the step
// towards the cursor and fastest through the one behind, and by default it turns the other way round after
// every circle, which cancels the drag.
// Returns whether the wiggle is on, and then in *gap how many milliseconds apart its points are to be told.
static bool reverse_steering(tenv* env, snake* me, int* xm, int* ym, float* gap) {
  static int side = 1;
  static float held_since;
  user_settings* usrs = &env->usr->usrs;
  game_data* gdata = &env->usr->gdata;
  // Too close to the head to mean a direction.
  if ((float)*xm * *xm + (float)*ym * *ym <= 256) return false;
  float wanted = atan2f(*ym, *xm);
  float off = fmodf(me->ang - wanted, PI2);
  if (off > PI2 / 2) off -= PI2;
  if (off < -PI2 / 2) off += PI2;
  if (usrs->reverse_pattern == REVERSE_SPIN) {
    static int step, turning = 1;
    static float step_since;
    // Not heading there yet: an ordinary turn.
    if (fabsf(off) > usrs->reverse_engage_angle * PI2 / 360) return false;
    int steps = usrs->reverse_spin_steps;
    if (usrs->reverse_spin_direction == REVERSE_SPIN_CLOCKWISE) turning = 1;
    else if (usrs->reverse_spin_direction == REVERSE_SPIN_COUNTER) turning = -1;
    if (step >= steps) step = 0;
    // A step's share of the circle's time: more towards the cursor (step 0), less behind. Over a circle they add up to it.
    float each = (float)usrs->reverse_spin_ms / steps, share = 1 + .6f * cosf(PI2 * step / steps);
    if (gdata->data.ctm - step_since >= each * share || gdata->data.ctm < step_since) {
      step_since = gdata->data.ctm;
      if (++step >= steps) {
        step = 0;
        if (usrs->reverse_spin_direction == REVERSE_SPIN_ALTERNATE) turning = -turning;
      }
    }
    float told = wanted + turning * PI2 * step / steps;
    *xm = (int)(cosf(told) * 400);
    *ym = (int)(sinf(told) * 400);
    // The shortest step is the one behind.
    *gap = fminf(50, each * .4f - 1);
    return true;
  }
  float behind = usrs->reverse_behind_angle * PI2 / 360, engage = fminf(usrs->reverse_engage_angle, usrs->reverse_behind_angle) * PI2 / 360;
  // Not heading there yet: an ordinary turn. Beyond the behind angle the two sides would also swap their meaning.
  if (fabsf(off) > engage) return false;
  // The sides are swapped by the clock, as a hand would: each is held for the interval and then the other is
  // taken. Waiting for the heading to cross over instead would make the wiggle as slow as the connection, since
  // the heading seen here follows what was told only after the way to the server and back. The heading only
  // leans the rhythm: the side that brings the snake back towards the cursor is held longer, the other shorter,
  // the more so the further it is off.
  float lean = engage > 0 ? off / engage : 0;
  if (lean > .85f) lean = .85f;
  if (lean < -.85f) lean = -.85f;
  float hold = fmaxf(usrs->reverse_interval_ms, 4) * (side == 1 ? 1 + lean : 1 - lean);
  if (gdata->data.ctm - held_since >= hold || gdata->data.ctm < held_since) {
    held_since = gdata->data.ctm;
    side = -side;
  }
  // Straight behind plus the behind angle is more than half a turn away on that side, so the shorter way
  // round is the other one: side 1 turns the heading down, side -1 up.
  float told = wanted + PI2 / 2 + side * behind;
  *xm = (int)(cosf(told) * 400);
  *ym = (int)(sinf(told) * 400);
  *gap = fminf(50, usrs->reverse_interval_ms - 1);
  return true;
}

// Applied only to human control. Keep a virtual unadjusted aim so cursor warps do not
// accumulate into the player's next requested heading.
static bool steering_adjust(tenv* env,snake* me,int* xm,int* ym){
#ifdef VLITHER_OBSERVER_ROUTES
 return false;
#else
 game_data* g=&env->usr->gdata;user_settings* s=&env->usr->usrs;
 float mx=env->ms->pos[0],my=env->ms->pos[1];double now=glfwGetTime();
 bool active=s->steering_avoid&&(s->hotkeys[HOTKEY_ASSIST].active?s->steering_assist:s->steering_normal)&&ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_STEERING_ADJUSTMENT)==1;
 bool captured=igGetCurrentContext()&&(igGetIO_Nil()->WantCaptureMouse||igGetIO_Nil()->WantCaptureKeyboard);
 if(!active||captured||me->dead||!glfwGetWindowAttrib(env->wnd->handle,GLFW_FOCUSED)||hotkey_binding_down(env,GLFW_KEY_LEFT)||hotkey_binding_down(env,GLFW_KEY_RIGHT)) {g->steering.valid=g->steering.mouse_held=false;return false;}
 if(g->steering.snake_id!=me->id||now-g->steering.at>.25||now<g->steering.at)g->steering.valid=g->steering.mouse_held=false;
 if(g->steering.mouse_held){g->steering.raw_x+=mx-g->steering.last_x;g->steering.raw_y+=my-g->steering.last_y;}else{g->steering.raw_x=mx;g->steering.raw_y=my;}
 g->steering.raw_x=fmaxf(0,fminf(env->ctx->size[0]-1,g->steering.raw_x));g->steering.raw_y=fmaxf(0,fminf(env->ctx->size[1]-1,g->steering.raw_y));
 float dx=g->steering.raw_x-env->ctx->size[0]*.5f,dy=g->steering.raw_y-env->ctx->size[1]*.5f,length=hypotf(dx,dy);
 g->steering.at=now;g->steering.snake_id=me->id;
 if(length<=16){g->steering.valid=g->steering.mouse_held=false;return false;}
 bool boosting=g->data.md||hotkey_binding_boost(s);
 steering_query q={.x=me->xx,.y=me->yy,.heading=me->ang,.speed=(boosting?fmaxf(me->sp,me->msp):me->sp)*15,.turn_rate=g->data.mamu*me->scang*me->spang*60,.radius=roundf(me->sc*29)*.5f,.wanted=atan2f(dy,dx),.horizon=s->steering_horizon,.margin=s->steering_margin,.max_angle=s->steering_max_angle*.01745329252f,.smoothing=s->steering_smoothing};
 q.previous=g->steering.valid?g->steering.angle:q.wanted;
 if(!(q.turn_rate>0&&q.speed>0&&q.radius>0)){g->steering.valid=g->steering.mouse_held=false;return false;}
 static steering_body bodies[4096];int count=0;bool overflow=false;float reach=q.speed*q.horizon+q.radius+q.margin+30;
 for(int i=0;i<tdarray_length(g->data.snakes)&&!overflow;i++){snake* other=g->data.snakes+i;if(other==me||other->dead)continue;
  float r=roundf(other->sc*29)*.5f,ax=other->xx,ay=other->yy;
  // Account for nearby approaching heads without expanding every body by a full width.
  steering_body head={ax,ay,ax+cosf(other->ang)*other->sp*3,ay+sinf(other->ang)*other->sp*3,r};
  if(steering_point_segment(q.x,q.y,head.ax,head.ay,head.bx,head.by)<reach+r)bodies[count++]=head;
  for(int j=tdarray_length(other->pts)-1;j>=0;j--){body_part* part=other->pts+j;float bx=part->xx,by=part->yy;
   if(!part->dying&&steering_point_segment(q.x,q.y,ax,ay,bx,by)<reach+r){if(count>=4096){overflow=true;break;}bodies[count++]=(steering_body){ax,ay,bx,by,r};}ax=bx;ay=by;
  }
  if(count>=4096)overflow=true;
 }
 // Never silently plan against a truncated obstacle list.
 if(overflow){g->steering.valid=g->steering.mouse_held=false;return false;}
 steering_path result=steering_plan(&q,bodies,count);g->steering.angle=result.angle;g->steering.valid=true;
 *xm=(int)lroundf(cosf(result.angle)*fmaxf(400,length));*ym=(int)lroundf(sinf(result.angle)*fmaxf(400,length));
 bool changed=fabsf(steering_wrap(result.angle-q.wanted))>.001f;
 if(s->steering_mouse&&(changed||g->steering.mouse_held)){
  float radius=fminf(length,300),x=changed?env->ctx->size[0]*.5f+cosf(result.angle)*radius:g->steering.raw_x,y=changed?env->ctx->size[1]*.5f+sinf(result.angle)*radius:g->steering.raw_y;
  x=fmaxf(1,fminf(env->ctx->size[0]-2,x));y=fmaxf(1,fminf(env->ctx->size[1]-2,y));
  glfwSetCursorPos(env->wnd->handle,x,y);env->ms->pos[0]=x;env->ms->pos[1]=y;g->steering.last_x=x;g->steering.last_y=y;g->steering.mouse_held=changed;
 }else g->steering.mouse_held=false;
 return changed;
#endif
}

void input(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  bool keyboard_captured=ui_social_game_keyboard_captured();
  hotkey_binding_update_boost(env,usrs,keyboard_captured);
  struct mg_connection* connection = gdata->connection;
#ifdef _WIN32
  if(gdata->background_join_bot&&(gdata->data.dead||glfwGetWindowAttrib(env->wnd->handle,GLFW_FOCUSED))){
    gdata->background_join_bot=false;
    if(!usrs->hotkeys[HOTKEY_BOT].active&&!gdata->bot.ai_steering){gdata->bot.output.xm=0;gdata->bot.output.ym=0;gdata->bot.output.accel=false;}
  }
#endif

  bool reverse_approved=usrs->reverse_enabled&&(!REVERSE_STEERING_DEV_ONLY||ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_REVERSE_STEERING)==1);
  bool reverse_pressed=hotkey_binding_pressed(env,usrs->reverse_steering_hotkey.key);
  user_settings_reverse_hotkey(usrs,reverse_approved,keyboard_captured,reverse_pressed,hotkey_binding_down(env,usrs->reverse_steering_hotkey.key));
  if(reverse_approved&&reverse_pressed&&!keyboard_captured)ui_settings_mark_seen("TEXT_HOTKEY_REVERSE_STEERING");
  if (connection && !gdata->data.wfpr) {
    if (gdata->data.ctm - gdata->data.last_ping_mtm >
        GAME_WEB_PING_MS) {
      gdata->data.last_ping_mtm = gdata->data.ctm;
      gdata->data.wfpr = true;
      mg_ws_send(connection, (uint8_t[]){251}, 1, WEBSOCKET_OP_BINARY);
    }
  }

  if (connection && gdata->data.follow_view && tdarray_length(gdata->data.snakes)) {
    int xm;
    int ym;

    int snakes_len = tdarray_length(gdata->data.snakes);
    snake* me = gdata->data.snakes + (snakes_len - 1);

    bool wiggling = false;
    float wiggle_gap = 50;
    if (usrs->hotkeys[HOTKEY_BOT].active || gdata->background_join_bot || gdata->minigame_bot || gdata->bot.ai_steering) {
      gdata->steering.valid=gdata->steering.mouse_held=false;
      xm = gdata->bot.output.xm;
      ym = gdata->bot.output.ym;
    } else {
      if (hotkey_binding_down(env, GLFW_KEY_LEFT))
        gdata->data.kd_l_frb += gdata->data.vfrb;
      if (hotkey_binding_down(env, GLFW_KEY_RIGHT))
        gdata->data.kd_r_frb += gdata->data.vfrb;

      if (gdata->data.kd_l_frb > 0 || gdata->data.kd_r_frb > 0)
        if (gdata->data.ctm - gdata->data.lkstm > 150) {
          gdata->data.lkstm = gdata->data.ctm;
          if (gdata->data.kd_r_frb > 0)
            if (gdata->data.kd_l_frb > gdata->data.kd_r_frb) {
              gdata->data.kd_l_frb -= gdata->data.kd_r_frb;
              gdata->data.kd_r_frb = 0;
            }
          if (gdata->data.kd_l_frb > 0)
            if (gdata->data.kd_r_frb > gdata->data.kd_l_frb) {
              gdata->data.kd_r_frb -= gdata->data.kd_l_frb;
              gdata->data.kd_l_frb = 0;
            }
          if (gdata->data.kd_l_frb > 0) {
            int v = gdata->data.kd_l_frb;
            if (v > 127) v = 127;
            gdata->data.kd_l_frb -= v;
            me->eang -= gdata->data.mamu * v * me->scang * me->spang;
            mg_ws_send(connection, (uint8_t[]){252, (uint8_t)v}, 2,
                       WEBSOCKET_OP_BINARY);
          } else if (gdata->data.kd_r_frb > 0) {
            int v = gdata->data.kd_r_frb;
            if (v > 127) v = 127;
            gdata->data.kd_r_frb -= v;
            me->eang += gdata->data.mamu * v * me->scang * me->spang;
            v += 128;
            mg_ws_send(connection, (uint8_t[]){252, (uint8_t)v}, 2,
                       WEBSOCKET_OP_BINARY);
          }
        }

      xm = (int)env->ms->pos[0] - ctx->size[0] / 2;
      ym = (int)env->ms->pos[1] - ctx->size[1] / 2;
      bool adjusting=steering_adjust(env,me,&xm,&ym);
      if (!adjusting && usrs->reverse_steering_hotkey.active)
        wiggling = reverse_steering(env, me, &xm, &ym, &wiggle_gap);
    }
    // During AI control the model alone chooses boost; human boost input cannot contaminate evaluation.
    gdata->data.wmd = (gdata->bot.ai_steering||gdata->background_join_bot||gdata->minigame_bot) ? gdata->bot.output.accel :
                      ((!game_showcase_active() && hotkey_binding_boost(usrs)) || gdata->bot.output.accel);

    if (gdata->data.md != gdata->data.wmd &&
        gdata->data.ctm - gdata->data.last_accel_mtm > GAME_WEB_BOOST_MS) {
      gdata->data.md = gdata->data.wmd;
      gdata->data.last_accel_mtm = gdata->data.ctm;
      mg_ws_send(connection, (uint8_t[]){gdata->data.md ? 253 : 254}, 1,
                 WEBSOCKET_OP_BINARY);
    }

    bool want_e = false;
    if (xm != gdata->data.lsxm || ym != gdata->data.lsym) want_e = true;
    me->eang = atan2f(ym, xm);
    float ang;
    // Keep all steering, including reverse steering, within the browser send cadence.
    float told_every = GAME_WEB_STEER_MS;
    if (want_e && gdata->data.ctm - gdata->data.last_e_mtm > told_every) {
      want_e = false;
      gdata->data.last_e_mtm = gdata->data.ctm;
      gdata->data.lsxm = xm;
      gdata->data.lsym = ym;
      float d2 = xm * xm + ym * ym;
      if (d2 > 256) {
        ang = atan2f(ym, xm);
        me->eang = ang;
      } else
        ang = me->wang;
      ang = fmodf(ang, PI2);
      if (ang < 0) ang += PI2;
      int sang = (int)floorf((250 + 1) * ang / PI2);
      if (sang != gdata->data.lsang) {
        gdata->data.lsang = sang;
        mg_ws_send(connection, (uint8_t[]){sang & 255}, 1, WEBSOCKET_OP_BINARY);
      }
    }
  }

  if(!connection||!gdata->data.follow_view)gdata->steering.valid=gdata->steering.mouse_held=false;

  // The wheel zooms only while the pointer is over the game itself: over a
  // window such as the chats, it scrolls that window and leaves the zoom alone.
  // Disable Zoom: neither the wheel nor the keys. The view zooms by itself instead, as the
  // original game does: out as the player's snake grows, by that game's own rule, which stops
  // at a little over half the starting zoom however large the snake gets. It drifts there
  // slowly, so a growth spurt never jerks the view.
  // Singleplayer always takes the wheel and keys: it is the practice ground for any zoom.
  if (usrs->disable_zoom && !gdata->data.local_world) {
    float target = DEFAULT_ZOOM;
    snake* me = get_snake(gdata, gdata->data.snake_id);
    if (me != NULL) target = DEFAULT_ZOOM * (0.64285f + 0.514285714f / fmaxf(1, (me->sct + 16) / 36.0f)) / (0.64285f + 0.514285714f);
    gdata->data.ms_zoom += (target - gdata->data.ms_zoom) * fminf(1, 0.02f * gdata->data.vfr);
  } else {
    if(!ui_social_game_keyboard_captured())gdata->data.ms_zoom *= expf(hotkey_binding_zoom(env,usrs,igIsWindowHovered(ImGuiHoveredFlags_ChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))*usrs->zoom_step);
    gdata->data.ms_zoom *= touch_controls_take_zoom();
  }

  gdata->data.ms_zoom =
      GLM_MAX(MAX_ZOOM_OUT, GLM_MIN(gdata->data.ms_zoom, MAX_ZOOM_IN));

  // hotkeys
  if (game_showcase_active()) {
    hotkey* laser = &usrs->hotkeys[HOTKEY_ASSIST];
    if (laser->mode||tkeyboard_binding_scroll(laser->key)) laser->active = hotkey_binding_down(env, laser->key);
    else laser->active ^= hotkey_binding_pressed(env, laser->key);
    usrs->hotkeys[HOTKEY_BOT].active = true;
    return;
  }
  usrs->hotkeys[HOTKEY_RESTART].active = false;
  usrs->hotkeys[HOTKEY_QUIT].active = false;

  for (int i = 0; i < NUM_HOTKEYS; i++) {
    hotkey* hk = usrs->hotkeys + i;
    if(i==HOTKEY_HUD){if(!ui_social_game_keyboard_captured()&&hotkey_binding_pressed(env,hk->key)){user_settings_cycle_hud(usrs);ui_settings_mark_seen("HUD_VISIBILITY_CYCLE");}hk->active=true;continue;}
    if(i==HOTKEY_BIG_FOOD&&server_incognito()){if(!ui_social_game_keyboard_captured()&&hotkey_binding_pressed(env,hk->key)){hk->active=server_cycle_incognito_view()==1;ui_settings_mark_seen("INCOGNITO_FOOD_CYCLE");}continue;}
    if(i==HOTKEY_BOT&&ui_social_chat_bot()){hk->active=true;continue;}
    if(ui_social_game_keyboard_captured()||gdata->minigame_bot){if(hk->mode||tkeyboard_binding_scroll(hk->key))hk->active=false;continue;}
    if (hk->mode||tkeyboard_binding_scroll(hk->key))
      hk->active = hotkey_binding_down(env, hk->key);
    else
      hk->active ^= hotkey_binding_pressed(env, hk->key);
  }

  hotkey* head_marker_hotkey = &usrs->head_marker_hotkey;
  if(ui_social_game_keyboard_captured()){if(head_marker_hotkey->mode||tkeyboard_binding_scroll(head_marker_hotkey->key))head_marker_hotkey->active=false;}
  else if (head_marker_hotkey->mode||tkeyboard_binding_scroll(head_marker_hotkey->key))
    head_marker_hotkey->active = hotkey_binding_down(env, head_marker_hotkey->key);
  else
    head_marker_hotkey->active ^= hotkey_binding_pressed(env, head_marker_hotkey->key);
  gameplay_mode* mode = usrs->modes + usrs->hotkeys[HOTKEY_ASSIST].active;
  if (mode->show_crosshair) igSetMouseCursor(ImGuiMouseCursor_None);
}
