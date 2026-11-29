#include "../game/leave_profile.h"
#include "callback.h"
#include "server.h"
#include "connection_policy.h"

#include "../game/food.h"
#include "../game/loop.h"
#include "../game/motion_clock.h"
#include "../ui/settings_benchmark.h"
#include "../game/snake.h"
#include "../game/skin_colors.h"
#include "../user.h"
#include "../ui/social_ui.h"
#include "../killcam/killcam.h"
#include "../ui/title_screen.h"

void snl(game_data* gdata, snake* o) {
  float orl = o->tl;
  o->tl = o->sct + fminf(1, o->fam);
  float d = o->tl - orl;
  int k = o->flpos;
  for (int j = 0; j < GD_EEZ; j++) {
    o->fls[k] -= d * gdata->data.xfas[j];
    k++;
    if (k >= GD_EEZ) k = 0;
  }
  o->fl = o->fls[o->flpos];
  o->fltg = GD_EEZ;
}

static void copy_safe_nickname(char* dst, const uint8_t* src, size_t length) {
  size_t copy_len = GLM_MIN(length, MAX_NICKNAME_LEN);
  for (size_t i = 0; i < copy_len; i++) {
    // Dear ImGui expects valid text. Replace control/non-ASCII bytes rather
    // than passing malformed server data through to its text renderer.
    uint8_t c = src[i];
    bool ordinary = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == ' ' || c == '_' ||
                    c == '-';
    dst[i] = ordinary ? (char)c : '?';
  }
  dst[copy_len] = '\0';
}

static server_death recent_deaths[32];
static int recent_death_next;
double server_clock(void) { return mg_millis() / 1000.0; }
static double own_kills[16];
static int own_kill_count;
static void note_own_kill(void) {
  if (own_kill_count == 16) { memmove(own_kills, own_kills + 1, sizeof(own_kills) - sizeof(own_kills[0])); own_kill_count--; }
  own_kills[own_kill_count++] = server_clock();
}
bool server_next_own_kill(double ready_before, double* at) {
  if (!own_kill_count || own_kills[0] > ready_before) return false;
  *at = own_kills[0];
  memmove(own_kills, own_kills + 1, sizeof(own_kills[0]) * --own_kill_count);
  return true;
}
int server_recent_deaths(double since, server_death* out, int capacity) {
  int count = 0;
  for (int i = 0; i < 32 && count < capacity; i++)
    if (recent_deaths[i].time >= since && recent_deaths[i].time > 0) out[count++] = recent_deaths[i];
  return count;
}

// Whether the game server is told nothing about who is playing.
static bool incognito_play;
static int incognito_view_stage,incognito_wire_cv,incognito_wire_accessory;
static char incognito_wire_name[MAX_NICKNAME_LEN+1];
void server_set_incognito(bool incognito) { incognito_play = incognito; incognito_view_stage=0; }
bool server_incognito(void) { return incognito_play; }

int server_incognito_view_stage(void){return incognito_play?incognito_view_stage:0;}
int server_cycle_incognito_view(void){return incognito_view_stage=(incognito_view_stage+1)%3;}
const char* server_view_nickname(const char* normal){return incognito_play&&incognito_view_stage==2?(incognito_wire_name[0]?incognito_wire_name:"Nameless"):normal;}
void server_apply_incognito_view(tenv* env){if(!incognito_play)return;game_data* g=&env->usr->gdata;snake* o=get_snake(g,g->data.snake_id);if(!o)return;user_settings* u=&env->usr->usrs;bool fake=incognito_view_stage==2;snprintf(o->nk,sizeof(o->nk),"%s",fake?incognito_wire_name:u->nickname);o->cv=fake?incognito_wire_cv:u->default_skin;o->accessory=fake?incognito_wire_accessory:u->accessory;o->cusk=false;o->cusk_len=0;if(!fake&&u->custom_skin){for(int i=0;u->skin_code[i]&&i<MAX_SKIN_CODE_LEN;i++)o->cusk_data[o->cusk_len++]=skin_color_group(get_cg_id(g,u->skin_code[i]));o->cusk=o->cusk_len>0;}snake_skin_sanitize(o);}

uint8_t* get_skin_compressed(tuser_data* usr) {
  user_settings* usrs = &usr->usrs;

  int skin_len = strlen(usrs->skin_code);
  uint8_t* reduced = tdarray_create(uint8_t);
  uint8_t sequence_count = 0;

  for (int i = 0; i < skin_len; i++) {
    sequence_count++;

    uint8_t cg_id = (uint8_t)skin_color_group(get_cg_id(&usr->gdata, usrs->skin_code[i]));

    if (sequence_count == 255 || usrs->skin_code[i + 1] != usrs->skin_code[i]) {
      tdarray_push(&reduced, &sequence_count);
      tdarray_push(&reduced, &cg_id);
      sequence_count = 0;
    }
  }
  return reduced;
}

// Whether the connection under way got as far as the game (for the connection log).
static bool login_done;

static void got_packet_padded(tenv* env, uint8_t* a, int a_len);

// Zero bytes after every packet handed to the handlers. They read fixed-size fields ahead of their
// length checks, so a truncated or hostile packet would otherwise read past the received data; with
// this padding such reads see zeros instead. It covers the longest unchecked stretch (a name of up
// to 255 bytes plus the fields around it).
#define PACKET_PAD 512

void got_packet(tenv* env, uint8_t* a, int a_len) {
  if (!a || a_len < 1) return;
  uint8_t small[4096];
  size_t need = (size_t)a_len + PACKET_PAD;
  uint8_t* buf = need <= sizeof(small) ? small : malloc(need);
  if (!buf) return;
  memcpy(buf, a, (size_t)a_len);
  memset(buf + a_len, 0, PACKET_PAD);
  got_packet_padded(env, buf, a_len);
  if (buf != small) free(buf);
}

static void got_packet_padded(tenv* env, uint8_t* a, int a_len) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  user_settings* usrs = &usr->usrs;
  game_data* gdata = &usr->gdata;
  struct mg_connection* c = gdata->connection;

  if(!a||a_len<1)return;
  char cmd = (char)a[0];
#ifdef CONNECT_TRACE
  // Built with -DCONNECT_TRACE: the packets of the login, to see how far a connection gets.
  if (gdata->conn != CONNECTED) printf("packet '%c' (%d bytes)\n", cmd >= 32 && cmd < 127 ? cmd : '?', a_len);
#endif

  int alen = a_len;
  int plen = a_len;
  int dlen = a_len - 1;

  int m = 1;
  if (cmd=='a'&&a_len<23) {
    server_log("  truncated login packet '%c' (%d bytes)",cmd,a_len);
    snprintf(usrs->last_connection_status,sizeof(usrs->last_connection_status),"Connection issue: Truncated login packet");
    if(c)c->is_closing=true;return;
  }
  if (cmd == '6') {
    uint8_t identifier[27];
    game_challenge_kind challenge = game_server_challenge_response_kind(a+1,(size_t)a_len-1,identifier);
    if(challenge==GAME_CHALLENGE_INVALID){
      server_log("  truncated server challenge (%d bytes)",a_len-1);
      printf("Login challenge rejected locally (%d bytes): truncated payload\n",a_len-1);
      snprintf(usrs->last_connection_status,sizeof(usrs->last_connection_status),"Connection issue: Truncated server challenge");
      c->is_closing=true;return;
    }
    mg_ws_send(c,identifier,sizeof(identifier),WEBSOCKET_OP_BINARY);

    // Incognito: no name, a default skin picked at random, nothing of the
    // player's own skin or cosmetic.
    bool incognito = incognito_play;
    char wire_nick[256];
    int nick_len = incognito ? 0 : (int)game_web_nickname(wire_nick,usrs->nickname);
#ifdef VLITHER_OBSERVER_ROUTES
    if(!incognito&&gdata->observer_join_name[0]){
      size_t length=game_observer_nickname(wire_nick,gdata->observer_join_name);
      if(length==(size_t)-1){snprintf(usrs->last_connection_status,sizeof(usrs->last_connection_status),"BattleDome name exceeds the protocol's 255-byte field");c->is_closing=true;return;}
      nick_len=(int)length;
    }
#endif
    bool send_custom_skin = usrs->custom_skin && !incognito;
    uint8_t* ba = NULL;
    uint8_t* skin_compressed = NULL;
    int skin_compressed_len = 0;
    // An NTL MOD tag travels in the header of the skin data, as NTL sends it, so that players with NTL
    // (and with this client) see it. With a default skin that header still needs skin data after it:
    // the default skin's own colours, which a client that knows no tags draws as the skin.
    int ntl_tag = incognito ? -1 : ui_ntl_tag_worn();
    bool send_skin_data = send_custom_skin || ntl_tag >= 0;

    if (send_custom_skin) {
      skin_compressed = get_skin_compressed(usr);
    } else if (send_skin_data) {
      skin_compressed = tdarray_create(uint8_t);
      const uint8_t* pattern = usr->gdata.default_skins[usrs->default_skin % NUM_DEFAULT_SKINS];
      for (int i = 0; i < pattern[0];) {
        uint8_t run = 1, color = pattern[1 + i];
        while (i + run < pattern[0] && pattern[1 + i + run] == color) run++;
        tdarray_push(&skin_compressed, &run);
        tdarray_push(&skin_compressed, &color);
        i += run;
      }
    }
    if (send_skin_data) {
      skin_compressed_len = tdarray_length(skin_compressed);
      ba = malloc(8 + 20 + nick_len + 8 + skin_compressed_len);
    } else {
      ba = malloc(8 + 20 + nick_len);
    }

    ba[0] = 115;
    ba[1] = 30;
    ba[2] = CLIENT_VERSION >> 8 & 255;
    ba[3] = CLIENT_VERSION & 255;
    uint8_t cwa[20] = {54, 206, 204, 169, 97, 178, 74,  136, 124, 117,
                       14, 210, 106, 236, 8,  208, 136, 213, 140, 111};
    for (int i = 0; i < 20; i++) {
      ba[4 + i] = cwa[i];
    }
    ba[24] = incognito ? rand() % NUM_DEFAULT_SKINS : usrs->default_skin;
    ba[25] = nick_len;
    int m = 26;
    for (int i = 0; i < nick_len; i++) {
      ba[m] = (uint8_t)wire_nick[i];
      m++;
    }
    ba[m] = 0;
    m++;
    ba[m] = incognito ? NO_ACCESSORY : usrs->accessory;
    m++;

    if (send_skin_data) {
      // NTL's header: [1] is 18 for one of its built-in tags ([0] 254) or 38 for one of its public tags,
      // [2] the default skin or 255 for a custom one, [6] the tag's number.
      ba[m++] = ntl_tag >= 0 && ntl_tag < 256 ? 254 : 255;
      ba[m++] = ntl_tag < 0 ? 255 : ntl_tag < 256 ? 18 : 38;
      ba[m++] = send_custom_skin ? 255 : usrs->default_skin;
      ba[m++] = 0;
      ba[m++] = 0;
      ba[m++] = 0;
      ba[m++] = ntl_tag >= 0 ? ntl_tag & 255 : rand() % 256;
      ba[m++] = rand() % 256;

      for (int i = 0; i < skin_compressed_len; i++) {
        ba[m] = skin_compressed[i];
        m++;
      }

      tdarray_destroy(skin_compressed);
    }

    mg_ws_send(c, ba, m, WEBSOCKET_OP_BINARY);
    server_log("  %s challenge response sent, setup sent (%d bytes)", "legacy", m);
    printf("Login challenge answered (%d bytes, %s); setup sent (%d bytes)\n", a_len-1, "legacy", m);
    free(ba);
  } else if (cmd == 'a') {
    server_log("  in the game");
    login_done = true;
    gdata->data.grd = a[m] << 16 | a[m + 1] << 8 | a[m + 2];
    m += 3;
    int nmscps = a[m] << 8 | a[m + 1];
    m += 2;
    gdata->data.sector_size = a[m] << 8 | a[m + 1];
    gdata->data.ssd256 = gdata->data.sector_size / 256.0f;
    m += 2;
    m += 2;
    gdata->data.spangdv = a[m] / 10.0f;
    m++;
    gdata->data.nsp1 = (a[m] << 8 | a[m + 1]) / 100.0f;
    m += 2;
    gdata->data.nsp2 = (a[m] << 8 | a[m + 1]) / 100.0f;
    m += 2;
    gdata->data.nsp3 = (a[m] << 8 | a[m + 1]) / 100.0f;
    m += 2;
    gdata->data.mamu = (a[m] << 8 | a[m + 1]) / 1e3;
    m += 2;
    gdata->data.mamu2 = (a[m] << 8 | a[m + 1]) / 1e3;
    m += 2;
    gdata->data.cst = (a[m] << 8 | a[m + 1]) / 1e3;
    m += 2;

    if (m < alen) {
      gdata->data.protocol_version = a[m];
      m++;
    }
    if (m < alen) {
      gdata->data.default_msl = a[m];
      m++;
    }

    if (m + 2 <= alen) {
      m += 2;
    }

    if (m + 3 <= alen) {
      gdata->data.flux_grd = a[m] << 16 | a[m + 1] << 8 | a[m + 2];
      m += 3;
    } else
      gdata->data.flux_grd = gdata->data.grd * .98;
    gdata->data.real_flux_grd = gdata->data.flux_grd;

    for (int i = 0; i < GD_FLXC; i++)
      gdata->data.flux_grds[i] = gdata->data.flux_grd;

    recalc_sep_mults(gdata);
    set_mscps(gdata, nmscps);
  } else if (cmd == 's') {
    int id = a[m] << 8 | a[m + 1];
    m += 2;

    if (dlen > 6) {
      snake o = {0};
#ifdef VLITHER_OBSERVER_ROUTES
      o.observer_life=gdata->observer_lifetimes[id];o.observer_life_cached=o.observer_life!=0;
#endif
      float ang =
          (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
      m += 3;
      int dir = a[m] - 48;
      m++;
      float wang =
          (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
      m += 3;
      float speed = (a[m] << 8 | a[m + 1]) / 1E3;
      m += 2;
      float fam = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 16777215.0f;
      m += 3;
      int cv = a[m];
      m++;
      float snx = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 5.0f;
      m += 3;
      float sny = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 5.0f;
      m += 3;
      int nl = a[m];
      m++;
      if (nl > alen - m) return;
      size_t cp_len = GLM_MIN(nl, MAX_NICKNAME_LEN);
      memcpy(o.nk, a + m, cp_len);
      o.nk[cp_len] = '\0';
      m += nl;
      if (m >= alen) return;
      int skl = a[m];
      m++;
      if (skl >= alen - m) return; // Includes the following accessory byte.
      // The eight bytes before the skin's colours, as NTL MOD fills them: [1] 18 with [0] 254 names one
      // of its built-in tags and 38 one of its public tags, by the number in [6]. With either, [2] is
      // the default skin the snake has (255: the custom one that follows).
      o.ntl_tag = -1;
      int ntl_default_skin = -1;
      if (skl >= 8 && (a[m + 1] == 18 || a[m + 1] == 38)) {
        if (a[m + 1] == 38) o.ntl_tag = 256 + a[m + 6];
        else if (a[m] == 254) o.ntl_tag = a[m + 6];
        if (a[m + 2] != 255) ntl_default_skin = a[m + 2];
      }
      if (skl > 0) snake_skin_decode(&o, a + m + (skl >= 8 ? 8 : 0), skl >= 8 ? (size_t)(skl - 8) : 0);
      m += skl;
      uint8_t accessory = a[m++];
      // Incognito: the server sends back the random skin and the empty name
      // everyone else sees. The player's own snake (the one awaited while
      // "dead") keeps their real name, skin and cosmetic on this screen.
      bool own_custom_skin = false;
      if (incognito_play && gdata->data.dead) {
        incognito_wire_cv=cv;incognito_wire_accessory=accessory;snprintf(incognito_wire_name,sizeof(incognito_wire_name),"%s",o.nk);
        own_custom_skin = usrs->custom_skin && usrs->skin_code[0];
        snprintf(o.nk, sizeof(o.nk), "%s", usrs->nickname);
        accessory = usrs->accessory;
        cv = usrs->default_skin;
        o.cusk_len = 0;
        if (usrs->custom_skin)
          for (int i = 0; usrs->skin_code[i] && o.cusk_len < MAX_SKIN_CODE_LEN; i++) {
            int cg_id = get_cg_id(gdata, usrs->skin_code[i]);
            o.cusk_data[o.cusk_len++] = (uint8_t)skin_color_group(cg_id);
          }
      }
      float msl = gdata->data.default_msl;
      float xx = 0;
      float yy = 0;
      float lx = 0;
      float ly = 0;
      bool fp = false;
      int alen_m2 = alen - 2;

      int pts_dp_len = tdarray_length(gdata->data.pts_dp);
      body_part* pts;
      if (pts_dp_len) {
        pts = gdata->data.pts_dp[pts_dp_len - 1];
        tdarray_pop(gdata->data.pts_dp);
        tdarray_clear(pts);
      } else
        pts = tdarray_create(body_part);

      body_part po = {0};

      while (m < alen) {
        lx = xx;
        ly = yy;
        if (!fp) {
          // tail
          xx = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 5.0f;
          m += 3;
          yy = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 5.0f;
          m += 3;
          lx = xx;
          ly = yy;
          fp = true;
        } else if (m == alen_m2) {
          // head
          float iang = a[m] << 8 | a[m + 1];
          po.iang = iang;
          m += 2;
          float ang = iang * GD_K64A;
          xx += cosf(ang) * gdata->data.default_msl;
          yy += sinf(ang) * gdata->data.default_msl;
        } else {
          // body
          xx += (a[m] - 127) / 2.0f;
          m++;
          yy += (a[m] - 127) / 2.0f;
          m++;
        }

        po.smu = 1;
        po.xx = xx;
        po.yy = yy;
        po.ltn = 1;
        po.ebx = xx - lx;
        po.eby = yy - ly;

        tdarray_push(&pts, &po);
      }

      int j = 0;
      int pts_len = tdarray_length(pts);
      float k = 1;
      for (int i = pts_len - 1; i >= 0; i--) {
        if (j < GD_SMUC_M3) {
          k = gdata->data.smus[j];
          j++;
        }
        pts[i].smu = k;
      }

      int gptz_dp_len = tdarray_length(gdata->data.gptz_dp);
      if (gptz_dp_len) {
        o.gptz = gdata->data.gptz_dp[gptz_dp_len - 1];
        tdarray_pop(gdata->data.gptz_dp);
        tdarray_clear(o.gptz);
      } else
        o.gptz = tdarray_create(gpt);

      o.pts = pts;
      if (pts) {
        o.pts = pts;
        o.sct = pts_len;
        if (pts[0].dying) o.sct--;
      };

      if (gdata->data.dead) {
        // player snake:
        usr->r->global.lview[0] = gdata->data.lview_xx;
        usr->r->global.lview[1] = gdata->data.lview_yy;

        gdata->data.snake_id = id;
        game_kills_start(&gdata->own_kills,mg_millis());gdata->data.kills=0;
        gdata->result_started=time(NULL);gdata->result_snake=(unsigned)id;gdata->result_owner=0;gdata->result_death_seen=gdata->result_social_death_seen=false;
        snprintf(gdata->result_server,sizeof(gdata->result_server),"%s",usrs->ipv4);
        {unsigned char random[16];gdata->result_game_id[0]=0;if(mg_random(random,sizeof(random))){for(int i=0;i<16;i++)snprintf(gdata->result_game_id+i*2,3,"%02x",random[i]);}}

#ifdef _WIN32
        // Arm only at successful spawn, never merely because focus is lost mid-game.
        gdata->background_join_bot = env->wnd && env->wnd->handle && !glfwGetWindowAttrib(env->wnd->handle,GLFW_FOCUSED);
#endif
        gdata->data.dead = false;
        gdata->data.follow_view = true;

        gdata->data.view_xx = xx;
        gdata->data.view_yy = yy;
        gdata->data.md = false;
        gdata->data.wmd = false;

        gdata->data.lfsx = -1;
        gdata->data.lfsy = -1;
        gdata->data.lfcv = 0;
        gdata->data.lfvsx = -1;
        gdata->data.lfvsy = -1;
        gdata->data.lfesid = -1;

        gdata->conn = CONNECTED;
        if (gdata->data.protocol_version != PROTOCOL_VERSION) {
          printf("Protocol version %d is not supported.\n", gdata->data.protocol_version);
          c->is_closing = true;
        }
        if(!settings_benchmark_active())glfwSetTime(0);
      }

      o.accessory = accessory;
      o.tl = o.sct + o.fam;
      o.cfl = o.tl - .6;
      o.id = id;
      o.xx = snx;
      o.yy = sny;
      o.cv = cv;
      o.cusk = skl != 0 || own_custom_skin;
      // A default skin sent the NTL way: the skin data is only there to carry the tag.
      if (ntl_default_skin >= 0 && !own_custom_skin) {
        o.cusk = false;
        o.cusk_len = 0;
        o.cv = ntl_default_skin;
      }
      snake_skin_sanitize(&o);
      o.sc = 1;
      o.ssp = gdata->data.nsp1 + gdata->data.nsp2 * o.sc;
      o.fsp = o.ssp + .1;
      o.msp = gdata->data.nsp3;
      o.ehang = ang;
      o.wehang = ang;
      o.msl = msl;
      o.ang = ang;
      o.eang = o.wang = wang;
      o.sp = o.tsp = speed;
      o.spang = o.sp / gdata->data.spangdv;
      if (o.spang > 1) o.spang = 1;
      o.fam = fam;
      o.sc = fminf(6, 1 + (o.sct - 2) / 106.0f);
      o.scang = .13 + .87 * powf((7 - o.sc) / 6.0f, 2);
      o.ssp = gdata->data.nsp1 + gdata->data.nsp2 * o.sc;
      o.fsp = o.ssp + .1;
      o.wsep = 6 * o.sc;
      float mwsep = GD_NSEP / 1;
      if (o.wsep < mwsep) o.wsep = mwsep;
      o.sep = o.wsep;
      snl(gdata, &o);
      tdarray_insert(&gdata->data.snakes, 0, &o);
    } else {
      bool is_kill = a[m] == 1;
#ifdef VLITHER_OBSERVER_ROUTES
      if(is_kill)gdata->observer_lifetimes[id]=0;
#endif
      m++;
      int snakes_len = tdarray_length(gdata->data.snakes);
      for (int i = snakes_len - 1; i >= 0; i--) {
        snake* o = gdata->data.snakes + i;
        if (o->id == id) {
          if (o->id == gdata->data.snake_id) {
            o->id = gdata->data.snake_id = -1;
          } else
            o->id = -1234;
          if (is_kill) {
            // Remembered with its score (as the leaderboard computes one) and where its head was.
            if (o->sct >= 0) {
              server_death* death = &recent_deaths[recent_death_next++ % 32];
              death->time = server_clock();
              death->score = game_score(gdata, o->sct, o->fam);
              death->x = o->xx + o->fx;
              death->y = o->yy + o->fy;
              snprintf(death->nick, sizeof(death->nick), "%s", o->nk);
            }
            o->dead = true;
            o->dead_amt = 0;
            o->edir = 0;
          } else {
            tdarray_push(&gdata->data.pts_dp, &o->pts);
            tdarray_push(&gdata->data.gptz_dp, &o->gptz);

            tdarray_remove(gdata->data.snakes, i);
          }
          break;
        }
      }
    }
  } else if (cmd == 'e' || cmd == 'E' || cmd == '3' || cmd == '4' ||
             cmd == '5' || cmd == 'd' || cmd == '7') {
    snake* o = NULL;
    bool is_my_snake = false;
    if (cmd == 'd' || cmd == '7' ||
        dlen <= 2 && (cmd == 'e' || cmd == 'E' || cmd == '3' || cmd == '4' ||
                      cmd == '5')) {
      int snakes_len = tdarray_length(gdata->data.snakes);
      // Such a packet can still arrive when no snake is left: the game was reset as it closed.
      o = snakes_len ? gdata->data.snakes + (snakes_len - 1) : NULL;
      is_my_snake = o != NULL;
    } else {
      int id = a[m] << 8 | a[m + 1];
      m += 2;
      o = get_snake(gdata, id);
    }

    if (o) {
      int dir = -1;
      float ang = -1;
      float wang = -1;
      float speed = -1;

      if (plen == 6) {
        if (cmd == 'e')
          dir = 1;
        else
          dir = 2;
        ang = a[m] * 2 * PI / 256.0f;
        m++;
        wang = a[m] * 2 * PI / 256.0f;
        m++;
        speed = a[m] / 18.0f;
        m++;
      } else if (plen == 5 || plen == 3) {
        if (cmd == 'e') {
          ang = a[m] * 2 * PI / 256.0f;
          m++;
          speed = a[m] / 18.0f;
          m++;
        } else if (cmd == 'E') {
          dir = 1;
          wang = a[m] * 2 * PI / 256.0f;
          m++;
          speed = a[m] / 18.0f;
          m++;
        } else if (cmd == '4') {
          dir = 2;
          wang = a[m] * 2 * PI / 256.0f;
          m++;
          speed = a[m] / 18.0f;
          m++;
        } else if (cmd == '3') {
          dir = 1;
          ang = a[m] * 2 * PI / 256.0f;
          m++;
          wang = a[m] * 2 * PI / 256.0f;
          m++;
        } else {
          if (cmd == '5') {
            dir = 2;
            ang = a[m] * 2 * PI / 256.0f;
            m++;
            wang = a[m] * 2 * PI / 256.0f;
            m++;
          }
        }
      } else {
        if (plen == 4 || plen == 2) {
          if (cmd == 'e') {
            ang = a[m] * 2 * PI / 256.0f;
            m++;
          } else if (cmd == 'E') {
            dir = 1;
            wang = a[m] * 2 * PI / 256.0f;
            m++;
          } else if (cmd == '4') {
            dir = 2;
            wang = a[m] * 2 * PI / 256.0f;
            m++;
          } else if (cmd == '3') {
            speed = a[m] / 18.0f;
            m++;
          } else if (cmd == 'd') {
            dir = 1;
            ang = a[m] * 2 * PI / 256.0f;
            m++;
            wang = a[m] * 2 * PI / 256.0f;
            m++;
            speed = a[m] / 18.0f;
            m++;
          } else if (cmd == '7') {
            dir = 2;
            ang = a[m] * 2 * PI / 256.0f;
            m++;
            wang = a[m] * 2 * PI / 256.0f;
            m++;
            speed = a[m] / 18.0f;
            m++;
          }
        }
      }

      if (dir != -1) o->dir = dir;
      if (ang != -1) {
        float da = fmodf(ang - o->ang, PI2);
        if (da < 0) da += PI2;
        if (da > PI) da -= PI2;
        int k = o->fapos;
        for (int j = 0; j < GD_AFC; j++) {
          o->fas[k] -= da * gdata->data.afas[j];
          k++;
          if (k >= GD_AFC) k = 0;
        }
        o->fatg = GD_AFC;
        o->ang = ang;
      }
      if (wang != -1) {
        o->wang = wang;
        if (!is_my_snake) o->eang = wang;
      }
      if (speed != -1) {
        o->sp = speed;
        o->spang = o->sp / gdata->data.spangdv;
        if (o->spang > 1) o->spang = 1;
      }
    }
  } else if (cmd == 'h') {
    int id = a[m] << 8 | a[m + 1];
    m += 2;
    float fam = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 16777215.0f;
    m += 3;
    snake* o = get_snake(gdata, id);
    if (o) {
      o->fam = fam;
      snl(gdata, o);
    }
  } else if (cmd == 'r') {
    int id = a[m] << 8 | a[m + 1];
    m += 2;
    snake* o = get_snake(gdata, id);
    if (o) {
      if (dlen >= 4) {
        o->fam = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 16777215.0f;
        m += 3;
      }
      int pts_len = tdarray_length(o->pts);
      for (int j = 0; j < pts_len; j++)
        if (!o->pts[j].dying) {
          o->pts[j].dying = true;
          o->sct--;
          o->sc = fminf(6, 1 + (o->sct - 2) / 106.0f);
          o->scang = .13 + .87 * powf((7 - o->sc) / 6.0f, 2);
          o->ssp = gdata->data.nsp1 + gdata->data.nsp2 * o->sc;
          o->fsp = o->ssp + .1;
          o->wsep = 6 * o->sc;
          float mwsep = GD_NSEP / 1;
          if (o->wsep < mwsep) o->wsep = mwsep;
          break;
        }
      snl(gdata, o);
    }
  } else if (cmd == 'R') {
    int snakes_len = tdarray_length(gdata->data.snakes);
    if (snakes_len) {
      snake* o = gdata->data.snakes + (snakes_len - 1);
      o->rsc = a[m];
    }
    m++;
  } else if (cmd == 'g' || cmd == 'n' || cmd == 'G' || cmd == 'N' ||
             cmd == '+' || cmd == '=') {
    bool adding_only = cmd == 'n' || cmd == 'N' || cmd == '+';
    snake* o = NULL;
    if (cmd == 'G' || cmd == 'N' || cmd == '=' && dlen == 6 ||
        cmd == '+' && dlen == 9) {
      int snakes_len = tdarray_length(gdata->data.snakes);
      // Such a packet can still arrive when no snake is left: the game was reset as it closed.
      o = snakes_len ? gdata->data.snakes + (snakes_len - 1) : NULL;
    } else {
      int id = a[m] << 8 | a[m + 1];
      m += 2;
      o = get_snake(gdata, id);
    }
    if (o) {
      if (adding_only)
        o->sct++;
      else {
        int pts_len = tdarray_length(o->pts);
        for (int j = 0; j < pts_len; j++)
          if (!o->pts[j].dying) {
            o->pts[j].dying = true;
            break;
          }
      }

      int pts_len = tdarray_length(o->pts);
      int lpo_i = pts_len - 1;
      float dx, dy, ox, oy, xx, yy;
      float dltn;
      float dsmu;
      float osmu;
      float d;
      body_part tmppo = {0};
      body_part* po = &tmppo;
      float msl = o->msl;
      if (cmd == '+' || cmd == '=') {
        float iang = a[m] << 8 | a[m + 1];
        po->iang = iang;
        m += 2;
        xx = a[m] << 8 | a[m + 1];
        m += 2;
        yy = a[m] << 8 | a[m + 1];
        m += 2;
      } else {
        float iang;
        if (cmd == 'G' && dlen == 2 || cmd == 'N' && dlen == 5 ||
            cmd == 'g' && dlen == 4 || cmd == 'n' && dlen == 7) {
          iang = a[m] << 8 | a[m + 1];
          m += 2;
        } else
          iang = o->pts[lpo_i].iang;

        po->iang = iang;
        float ang = iang * GD_K64A;
        xx = o->pts[lpo_i].xx + cosf(ang) * msl;
        yy = o->pts[lpo_i].yy + sinf(ang) * msl;
      }

      if (adding_only) {
        o->fam = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 16777215.0f;
        m += 3;
      }

      po->fpos = 0;
      po->ftg = 0;
      po->smu = 1;
      po->fsmu = 0;
      po->xx = xx;
      po->yy = yy;
      po->fx = 0;
      po->fy = 0;
      po->fltn = 0;
      po->da = 0;
      po->ltn = sqrtf(powf(po->xx - o->pts[lpo_i].xx, 2) +
                      powf(po->yy - o->pts[lpo_i].yy, 2)) /
                msl;
      po->ebx = po->xx - o->pts[lpo_i].xx;
      po->eby = po->yy - o->pts[lpo_i].yy;

      tdarray_push(&o->pts, po);
      po = o->pts + (tdarray_length(o->pts) - 1);

      if (o->iiv) {
        float hx = o->xx + o->fx;
        float hy = o->yy + o->fy;
        dx = hx - (o->pts[lpo_i].xx + o->pts[lpo_i].fx);
        dy = hy - (o->pts[lpo_i].yy + o->pts[lpo_i].fy);
        d = sqrtf(dx * dx + dy * dy);

        if (d > 1) {
          dx /= d;
          dy /= d;
        }
        float d2 = po->ltn * msl;
        float d3 = 0;
        if (d < msl)
          d3 = d;
        else
          d3 = d2;
        ox = o->pts[lpo_i].xx + o->pts[lpo_i].fx + dx * d3;
        oy = o->pts[lpo_i].yy + o->pts[lpo_i].fy + dy * d3;
        dltn = 1 - d3 / d2;
        dx = po->xx - ox;
        dy = po->yy - oy;
        int k = po->fpos;
        for (int j = 0; j < GD_EEZ; j++) {
          po->fxs[k] -= dx * gdata->data.xfas[j];
          po->fys[k] -= dy * gdata->data.xfas[j];
          po->fltns[k] -= dltn * gdata->data.xfas[j];
          k++;
          if (k >= GD_EEZ) k = 0;
        }
        po->fx = po->fxs[po->fpos];
        po->fy = po->fys[po->fpos];
        po->fltn = po->fltns[po->fpos];
        po->fsmu = po->fsmus[po->fpos];
        po->ftg = GD_EEZ;
      }
      int n2 = 3;
      pts_len = tdarray_length(o->pts);
      int k = pts_len - 3;
      int lmpo_i;
      int mpo_i;

      if (k >= 1) {
        lmpo_i = k;
        int n = 0;
        float mv = 0;
        dsmu = 0;
        for (int m = k - 1; m >= 0; m--) {
          mpo_i = m;
          n++;
          ox = o->pts[mpo_i].xx;
          oy = o->pts[mpo_i].yy;
          osmu = o->pts[mpo_i].smu;
          if (n <= 4) mv = gdata->data.cst * n / 4.0f;
          o->pts[mpo_i].xx += (o->pts[lmpo_i].xx - o->pts[mpo_i].xx) * mv;
          o->pts[mpo_i].yy += (o->pts[lmpo_i].yy - o->pts[mpo_i].yy) * mv;
          if (o->pts[mpo_i].smu != gdata->data.smus[n2]) {
            osmu = o->pts[mpo_i].smu;
            o->pts[mpo_i].smu = gdata->data.smus[n2];
            dsmu = o->pts[mpo_i].smu - osmu;
          } else
            dsmu = 0;
          if (n2 < GD_SMUC_M3) n2++;
          if (o->iiv) {
            dx = o->pts[mpo_i].xx - ox;
            dy = o->pts[mpo_i].yy - oy;
            k = o->pts[mpo_i].fpos;
            for (int j = 0; j < GD_EEZ; j++) {
              o->pts[mpo_i].fxs[k] -= dx * gdata->data.xfas[j];
              o->pts[mpo_i].fys[k] -= dy * gdata->data.xfas[j];
              o->pts[mpo_i].fsmus[k] -= dsmu * gdata->data.xfas[j];
              k++;
              if (k >= GD_EEZ) k = 0;
            }
            o->pts[mpo_i].fx = o->pts[mpo_i].fxs[o->pts[mpo_i].fpos];
            o->pts[mpo_i].fy = o->pts[mpo_i].fys[o->pts[mpo_i].fpos];
            o->pts[mpo_i].fsmu = o->pts[mpo_i].fsmus[o->pts[mpo_i].fpos];
            o->pts[mpo_i].ftg = GD_EEZ;
          }
          lmpo_i = mpo_i;
        }
      }
      o->sc = fminf(6, 1 + (o->sct - 2) / 106.0f);
      o->scang = .13 + .87 * powf((7 - o->sc) / 6.0f, 2);
      o->ssp = gdata->data.nsp1 + gdata->data.nsp2 * o->sc;
      o->fsp = o->ssp + .1;
      o->wsep = 6 * o->sc;
      float mwsep = GD_NSEP / 1;
      if (o->wsep < mwsep) o->wsep = mwsep;
      if (adding_only) snl(gdata, o);
      float csp = o->sp * (gdata->data.etm / 8.0f) / 4.0f;
      csp *= gdata->data.lag_mult;
      float ochl = o->chl - 1;
      o->chl = csp / o->msl;
      dx = xx - o->xx;
      dy = yy - o->yy;
      float dchl = o->chl - ochl;
      o->xx = xx;
      o->yy = yy;
      k = o->fpos;
      float phase = motion_phase(gdata->data.fr);
      for (int j = 0; j < GD_EEZ; j++) {
        float weight = motion_correction_weight(gdata->data.xfas, GD_EEZ, j, phase);
        o->fxs[k] -= dx * weight;
        o->fys[k] -= dy * weight;
        o->fchls[k] -= dchl * weight;
        k++;
        if (k >= GD_EEZ) k = 0;
      }
      o->ftg = GD_EEZ;
      motion_head_tick(o, 0, phase);
    }
  } else if (cmd == 'p') {
    gdata->data.wfpr = false;

    int previous_ping = gdata->data.ping;
    int current_ping =
        (int)roundf(gdata->data.ctm - gdata->data.last_ping_mtm);
    if (gdata->data.ping_samples == 0 ||
        abs(current_ping - previous_ping) <= 1) {
      gdata->data.ping_trend = 0;
    } else {
      gdata->data.ping_trend = current_ping > previous_ping ? 1 : -1;
    }
    gdata->data.previous_ping = previous_ping;
    gdata->data.ping = current_ping;
    gdata->data.pings[gdata->data.cping] = current_ping;
    gdata->data.cping = (gdata->data.cping + 1) % PING_SAMPLE_COUNT;
    if (gdata->data.ping_samples < PING_SAMPLE_COUNT) {
      gdata->data.ping_samples++;
    }
    if (gdata->data.lagging) {
      gdata->data.etm *= gdata->data.lag_mult;
      gdata->data.lagging = false;
    }
  } else if (cmd == 'z') {
    gdata->data.real_flux_grd = a[m] << 16 | a[m + 1] << 8 | a[m + 2];
    m += 3;
    int k = gdata->data.flux_grd_pos;
    for (int j = 0; j < GD_FLXC; j++) {
      gdata->data.flux_grds[k] =
          gdata->data.flux_grds[k] +
          (gdata->data.real_flux_grd - gdata->data.flux_grds[k]) *
              gdata->data.flxas[j];
      k++;
      if (k >= GD_FLXC) k = 0;
    }
    gdata->data.flx_tg = GD_FLXC;
  } else if (cmd == 'F') {
    int sx = a[m];
    m++;
    int sy = a[m];
    m++;
    float axx = sx * gdata->data.sector_size;
    float ayy = sy * gdata->data.sector_size;
    float xx, yy;
    int rx, ry;
    int cv;
    float rad;
    int id;
    while (m < alen) {
      cv = a[m];
      m++;
      rx = a[m];
      m++;
      ry = a[m];
      m++;
      xx = axx + rx * gdata->data.ssd256;
      yy = ayy + ry * gdata->data.ssd256;
      rad = a[m] / 5.0f;
      m++;
      id = sx << 24 | sy << 16 | rx << 8 | ry;
      tdarray_push(
          &gdata->data.foods,
          (&(food){.id = id,
                   .cv = cv % NUM_COLOR_GROUPS,
                   .cv2 = GLM_MIN(NUM_FOOD_SIZES - 1, GLM_MAX(0, (int)floorf(NUM_FOOD_SIZES * rad / 16.5f))),
                   .xx = xx,
                   .yy = yy,
                   .rsp = 3,
                   .rad = 1e-5,
                   .sz = rad,
                   .lrrad = 1e-5,
                   .gfr = rand() % 64,
                   .gr = 0.65f + 0.1f * rad,
                   .wsp = (2 * ((float)rand() / RAND_MAX) - 1) * 0.0225f,
                   .sx = sx,
                   .sy = sy}));
    }
  } else if (cmd == 'b' || cmd == 'f') {
    int sx, sy;
    if (dlen >= 5) {
      sx = a[m];
      m++;
      sy = a[m];
      m++;
      gdata->data.lfsx = sx;
      gdata->data.lfsy = sy;
    } else {
      sx = gdata->data.lfsx;
      sy = gdata->data.lfsy;
    }
    int rx = a[m];
    m++;
    int ry = a[m];
    m++;
    float xx = sx * gdata->data.sector_size + rx * gdata->data.ssd256;
    float yy = sy * gdata->data.sector_size + ry * gdata->data.ssd256;
    int id = sx << 24 | sy << 16 | rx << 8 | ry;
    int cv;
    if (dlen == 4 || dlen == 6) {
      cv = a[m];
      m++;
      gdata->data.lfcv = cv;
    } else
      cv = gdata->data.lfcv;
    float rad = a[m] / 5.0f;
    m++;
    tdarray_push(&gdata->data.foods,
                 (&(food){.id = id,
                          .cv = cv % NUM_COLOR_GROUPS,
                          .cv2 = GLM_MIN(NUM_FOOD_SIZES - 1, GLM_MAX(0, (int)floorf(NUM_FOOD_SIZES * rad / 16.5f))),
                          .xx = xx,
                          .yy = yy,
                          .rsp = (cmd == 'b') ? 3 : 1,
                          .rad = 1e-5,
                          .sz = rad,
                          .lrrad = 1e-5,
                          .gfr = rand() % 64,
                          .gr = 0.65f + 0.1f * rad,
                          .wsp = (2 * ((float)rand() / RAND_MAX) - 1) * 0.0225f,
                          .sx = sx,
                          .sy = sy}));
  } else if (cmd == 'c' || cmd == 'C' || cmd == '<') {
    int id;
    int ebid = -1;
    int sx, sy, rx, ry;
    if (cmd == 'c' && dlen == 2 || cmd == '<' && dlen == 4 ||
        cmd == 'C' && dlen == 2) {
      sx = gdata->data.lfvsx;
      sy = gdata->data.lfvsy;
    } else {
      sx = a[m];
      m++;
      sy = a[m];
      m++;
      gdata->data.lfvsx = sx;
      gdata->data.lfvsy = sy;
    }
    rx = a[m];
    m++;
    ry = a[m];
    m++;
    id = sx << 24 | sy << 16 | rx << 8 | ry;
    if (cmd == '<') {
      ebid = a[m] << 8 | a[m + 1];
      m += 2;
      gdata->data.lfesid = ebid;
    } else if (cmd == 'C')
      ebid = gdata->data.lfesid;

    int cm1 = (int)tdarray_length(gdata->data.foods) - 1;
    for (int i = cm1; i >= 0; i--) {
      food* fo = gdata->data.foods + i;
      if (fo->id == id) {
        fo->eaten = true;
        if (ebid >= 0) {
          fo->ebid = ebid;
          fo->eaten_fr = 0;
        } else {
          if (i != cm1) {
            gdata->data.foods[i] = gdata->data.foods[cm1];
          }
          tdarray_pop(gdata->data.foods);
          cm1--;
        }
        id = -1;
        break;
      }
    }
  } else if (cmd == 'w') {
    int xx = a[m];
    m++;
    int yy = a[m];
    m++;

    int cm1 = (int)tdarray_length(gdata->data.foods) - 1;
    for (int i = cm1; i >= 0; i--) {
      food* fo = gdata->data.foods + i;
      if (fo->sx == xx)
        if (fo->sy == yy) {
          if (i != cm1) {
            gdata->data.foods[i] = gdata->data.foods[cm1];
          }
          tdarray_pop(gdata->data.foods);
          cm1--;
        }
    }
  } else if (cmd == 'j') {
    int id = a[m] << 8 | a[m + 1];
    m += 2;
    float xx = 1 + (a[m] << 8 | a[m + 1]) * 3;
    m += 2;
    float yy = 1 + (a[m] << 8 | a[m + 1]) * 3;
    m += 2;
    prey* pr = NULL;
    int preys_len = tdarray_length(gdata->data.preys);
    for (int i = preys_len - 1; i >= 0; i--) {
      if (gdata->data.preys[i].id == id) {
        pr = gdata->data.preys + i;
        break;
      }
    }
    if (pr) {
      float csp = pr->sp * (gdata->data.etm / 8) / 4;
      csp *= gdata->data.lag_mult;
      float ox = pr->xx;
      float oy = pr->yy;
      if (dlen == 15) {
        pr->dir = a[m] - 48;
        m++;
        pr->ang =
            (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
        m += 3;
        pr->wang =
            (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
        m += 3;
        pr->sp = (a[m] << 8 | a[m + 1]) / 1E3;
        m += 2;
      } else if (dlen == 11) {
        pr->ang =
            (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
        m += 3;
        pr->sp = (a[m] << 8 | a[m + 1]) / 1E3;
        m += 2;
      } else if (dlen == 12) {
        pr->dir = a[m] - 48;
        m++;
        pr->wang =
            (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
        m += 3;
        pr->sp = (a[m] << 8 | a[m + 1]) / 1E3;
        m += 2;
      } else if (dlen == 13) {
        pr->dir = a[m] - 48;
        m++;
        pr->ang =
            (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
        m += 3;
        pr->wang =
            (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
        m += 3;
      } else if (dlen == 9) {
        pr->ang =
            (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
        m += 3;
      } else if (dlen == 10) {
        pr->dir = a[m] - 48;
        m++;
        pr->wang =
            (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
        m += 3;
      } else if (dlen == 8) {
        pr->sp = (a[m] << 8 | a[m + 1]) / 1E3;
        m += 2;
      }
      pr->xx = xx + cosf(pr->ang) * csp;
      pr->yy = yy + sinf(pr->ang) * csp;
      float dx = pr->xx - ox;
      float dy = pr->yy - oy;
      int k = pr->fpos;
      for (int j = 0; j < GD_EEZ; j++) {
        pr->fxs[k] -= dx * gdata->data.xfas[j];
        pr->fys[k] -= dy * gdata->data.xfas[j];
        k++;
        if (k >= GD_EEZ) k = 0;
      }
      pr->fx = pr->fxs[pr->fpos];
      pr->fy = pr->fys[pr->fpos];
      pr->ftg = GD_EEZ;
    }
  } else if (cmd == 'y') {
    int id = a[m] << 8 | a[m + 1];
    m += 2;
    if (dlen == 2) {
      int preys_len = tdarray_length(gdata->data.preys);
      for (int i = preys_len - 1; i >= 0; i--) {
        prey* pr = gdata->data.preys + i;
        if (pr->id == id) {
          tdarray_remove(gdata->data.preys, i);
          break;
        }
      }
    }
    else if (dlen == 4) {
      int ebid = a[m] << 8 | a[m + 1];
      m += 2;
      int preys_len = tdarray_length(gdata->data.preys);
      for (int i = preys_len - 1; i >= 0; i--) {
        prey* pr = gdata->data.preys + i;
        if (pr->id == id) {
          pr->eaten = true;
          pr->ebid = ebid;
          if (get_snake(gdata, ebid))
            pr->eaten_fr = 0;
          else {
            tdarray_remove(gdata->data.preys, i);
          }
          break;
        }
      }
    } else {
      int cv = a[m];
      m++;
      float xx = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 5.0f;
      m += 3;
      float yy = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 5.0f;
      m += 3;
      float rad = a[m] / 5.0f;
      m++;
      int dir = a[m] - 48;
      m++;
      float wang =
          (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
      m += 3;
      float ang =
          (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) * 2 * PI / 16777215.0f;
      m += 3;
      float speed = (a[m] << 8 | a[m + 1]) / 1E3;
      m += 2;

      tdarray_push(&gdata->data.preys, (&(prey){
        .id = id,
        .xx = xx,
        .yy = yy,
        .rad = 1e-5,
        .sz = rad,
        .cv = cv % NUM_COLOR_GROUPS,
        .dir = dir,
        .wang = wang,
        .ang = ang,
        .sp = speed,
        .gfr = rand() % 64,
        .gr = 0.5f + ((float)rand() / (float)RAND_MAX) * 0.15f + 0.1f * 6, // * rad
        .cv2 = GLM_MIN(NUM_PREY_SIZES - 1, GLM_MAX(0, (int)floorf(NUM_PREY_SIZES * rad / 9)))
      }));
    }
  } else if (cmd == 'M') {
    int sz = a[m] << 8 | a[m + 1];
    m += 2;
    if (sz > MAX_MINIMAP_SIZE) sz = MAX_MINIMAP_SIZE;
    if (gdata->data.mmsz != sz) gdata->data.mmsz = sz;

    for (int row = 0; row < gdata->data.mmsz; row++)
      memset(gdata->data.mm_data + row * MAX_MINIMAP_SIZE, 0, gdata->data.mmsz);

    int i;
    int k = 0;
    int xx = gdata->data.mmsz - 1;
    int yy = gdata->data.mmsz - 1;
    while (m < alen) {
      if (yy < 0) break;
      k = a[m++];
      if (k >= 128) {
        if (k == 255)
          k = 126 * a[m++];
        else
          k -= 128;
        for (i = 0; i < k; i++) {
          xx--;
          if (xx < 0) {
            xx = gdata->data.mmsz - 1;
            yy--;
            if (yy < 0) break;
          }
        }
      } else
        for (i = 0; i < 7; i++) {
          if ((k & gdata->u_m[i]) > 0) {
            gdata->data.mm_data[yy * MAX_MINIMAP_SIZE + xx] = 255;
          }
          xx--;
          if (xx < 0) {
            xx = gdata->data.mmsz - 1;
            yy--;
            if (yy < 0) break;
          }
        }
    }
    if (!gdata->data.mmgad) {
      gdata->data.mmgad = true;
    }
  } else if (cmd == 'V') {
    int i;
    int j;
    int k = 0;
    int xx = gdata->data.mmsz - 1;
    int yy = gdata->data.mmsz - 1;
    while (m < alen) {
      if (yy < 0) break;
      k = a[m++];
      if (k >= 128) {
        if (k == 255)
          k = 126 * a[m++];
        else
          k -= 128;
        for (i = 0; i < k; i++) {
          xx--;
          if (xx < 0) {
            xx = gdata->data.mmsz - 1;
            yy--;
            if (yy < 0) break;
          }
        }
      } else
        for (i = 0; i < 7; i++) {
          if ((k & gdata->u_m[i]) > 0) {
            j = yy * MAX_MINIMAP_SIZE + xx;
            if (gdata->data.mm_data[j] == 255) {
              gdata->data.mm_data[j] = 0;
            } else {
              gdata->data.mm_data[j] = 255;
            }
          }
          xx--;
          if (xx < 0) {
            xx = gdata->data.mmsz - 1;
            yy--;
            if (yy < 0) break;
          }
        }
    }
  } else if (cmd == 'l') {
    gdata->data.gotlb = true;

    if (alen < m + 5) return;
    gdata->data.lb_pos = a[m];
    int pos = 0;
    m++;
    gdata->data.rank = a[m] << 8 | a[m + 1];
    m += 2;
    gdata->data.slither_count = a[m] << 8 | a[m + 1];
    m += 2;

    // At most NUM_LEADERBOARD_ENTRIES rows fit, each a 7-byte head and its name; the rest is ignored.
    while (m + 7 <= alen && pos < NUM_LEADERBOARD_ENTRIES) {
      pos++;
      int sct = a[m] << 8 | a[m + 1];
      m += 2;
      float fam = (a[m] << 16 | a[m + 1] << 8 | a[m + 2]) / 16777215.0f;
      m += 3;
      gdata->data.lb.entries[pos - 1].score = game_score(gdata, sct, fam);
      gdata->data.lb.entries[pos - 1].cv = a[m] % 9;
      m++;
      int nl = a[m];
      m++;
      if (gdata->data.lb_pos == pos) {
        memcpy(gdata->data.lb.entries[pos - 1].nickname, usrs->nickname, MAX_NICKNAME_LEN + 1);
      } else {
        size_t cp_len = GLM_MIN(nl, MAX_NICKNAME_LEN);
        if (cp_len > (size_t)(alen - m)) cp_len = (size_t)(alen - m);
        memcpy(gdata->data.lb.entries[pos - 1].nickname, a + m, cp_len);
        gdata->data.lb.entries[pos - 1].nickname[cp_len] = '\0';
      }
      m += nl;
    }
  } else if (cmd == 'k') {
    // One snake's kill count: the snake's id, then how many it has killed so far. Only the
    // player's own snake's is theirs. Some servers (the BattleDome ones) send it for every
    // snake; counting each as a kill of the player's gave 57 kills for one.
    if (alen >= m + 5) {
      int killer = a[m] << 8 | a[m + 1];
      int count = a[m + 2] << 16 | a[m + 3] << 8 | a[m + 4];
      if (gdata->data.snake_id >= 0 && killer == gdata->data.snake_id) {
        if(game_kills_absolute(&gdata->own_kills,(unsigned)count,mg_millis()))note_own_kill();
        gdata->data.kills=gdata->own_kills.kills;
      }
      // The snake that made the kill (Snake Limbs shows it). The first count heard of another snake may
      // be kills made out of sight; the player's own starts at none.
      snake* by = get_snake(gdata, killer);
      if(killer==gdata->data.snake_id)count=gdata->data.kills;
      if (by) {
        if (count > by->kills_count && (by->kills_known || killer == gdata->data.snake_id)) { by->kill_shown = true; by->kill_since = 0; }
        by->kills_count = count;
        by->kills_known = true;
      }
    } else if (alen == m) {
      // A server that only says "you killed one".
      if(game_kills_one(&gdata->own_kills,mg_millis()))note_own_kill();
      gdata->data.kills=gdata->own_kills.kills;
      snake* by = get_snake(gdata, gdata->data.snake_id);
      if (by) { by->kill_shown = true; by->kill_since = 0; }
    }
  } else if (cmd == 'v') {
    if(gdata->result_death_seen)return;gdata->result_death_seen=true;
    gdata->data.follow_view = false;
    gdata->data.lview_xx = gdata->data.view_xx;
    gdata->data.lview_yy = gdata->data.view_yy;
    if (game_showcase_active()||settings_benchmark_active()) { c->is_closing = true; return; }
    usrs->kills = gdata->data.kills;
    usrs->score = gdata->data.score;
    usrs->play_time = gdata->data.play_etm;
    if (gdata->data.kills > usrs->top_kills)
      usrs->top_kills = gdata->data.kills;
    if (gdata->data.score > usrs->top_score)
      usrs->top_score = gdata->data.score;
    usrs->total_kills += gdata->data.kills;
    usrs->total_play_time += gdata->data.play_etm;
    ui_title_screen_record_play(usrs->ipv4, gdata->data.play_etm);
    ui_social_record_death(env);
    killcam_note_death();
    strcpy(usrs->last_connection_status, "You Died");
    usrs->last_connection_intentional = false;

    save_user_settings(usrs);

    if (usrs->instant_restart) {
      gdata->restart_req = true;
      c->is_closing = true;
    }
  }
}

void server_callback(struct mg_connection* c, int ev, void* ev_data) {
  tenv* env = c->fn_data;
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;

  // What an earlier attempt's socket still reports is no longer the game's business: only the latest
  // connection counts (as the official client drops everything from a socket that is not its current one).
  // MG_EV_OPEN runs synchronously inside mg_ws_connect, before it returns.
  // Adopt that socket here so immediate resolve/connect errors are not discarded.
  if (ev != MG_EV_OPEN && c != gdata->connection) {
    if (ev == MG_EV_ERROR) { server_log("  (an earlier socket: error %s)", ev_data ? (const char*)ev_data : "?"); c->is_closing = true; }
    else if (ev == MG_EV_CLOSE) server_log("  (an earlier socket closed)");
    return;
  }
#ifdef VLITHER_OBSERVER_ROUTES
  // The observers' own IPv6 addresses (observer/ipv6_source.h): bound after socket() and before connect().
  if (ev == MG_EV_RESOLVE) {
    extern void observer_bind_source(long fd, bool remote_ipv6);
    observer_bind_source((long)(size_t)c->fd, c->rem.is_ip6);
  }
#endif
  if (ev == MG_EV_OPEN) {
    gdata->connection = c;
    strcpy(usrs->last_connection_status, "Connecting");
    usrs->last_connection_intentional = false;
    login_done = false;
    const char* url = ev_data ? (const char*)ev_data : "";
    const char* family = strstr(url, "://[") ? "IPv6" : "IPv4";
    printf("Connection Opened (%s): %s\n", family, url);
    server_log("  opened (%s): %s", family, url);
  } else if (ev == MG_EV_CONNECT) {
    printf("TCP connected (%s)\n", c->rem.is_ip6 ? "IPv6" : "IPv4");
    server_log("  TCP connected (%s)", c->rem.is_ip6 ? "IPv6" : "IPv4");
  } else if (ev == MG_EV_WS_OPEN) {
    printf("Connection established (%s)\n", c->rem.is_ip6 ? "IPv6" : "IPv4");
    server_log("  socket open, login begun");
    login_done = false;

    mg_ws_send(c, (uint8_t[]){1}, 1, WEBSOCKET_OP_BINARY);
    mg_ws_send(c, (uint8_t[]){'c', 0}, 2, WEBSOCKET_OP_BINARY);
  } else if (ev == MG_EV_WS_MSG) {
    struct mg_ws_message* msg = (struct mg_ws_message*)ev_data;
    if(!msg->data.len)return;
#ifdef VLITHER_OBSERVER_ROUTES
    env->usr->gdata.observer_heard_at=(long long)time(NULL);
    env->usr->gdata.observer_heard_ms=mg_millis();
#endif
    game_packet_reader reader={(const uint8_t*)msg->data.buf,msg->data.len,0,(uint8_t)msg->data.buf[0]<32};
    const uint8_t* packet;size_t length;int read;
    while((read=game_packet_next(&reader,&packet,&length))>0)got_packet(env,(uint8_t*)packet,(int)length);
    if(read<0){
      server_log("  malformed packed message (%zu bytes)",msg->data.len);
      snprintf(usrs->last_connection_status,sizeof(usrs->last_connection_status),"Connection issue: Malformed packet framing");
      c->is_closing=true;
    }
  } else if (ev == MG_EV_WS_CTL) {
    struct mg_ws_message* msg = (struct mg_ws_message*)ev_data;
    if ((msg->flags & 15) == WEBSOCKET_OP_CLOSE) {
      unsigned code = msg->data.len >= 2 ? ((unsigned char)msg->data.buf[0] << 8) | (unsigned char)msg->data.buf[1] : 1005;
      printf("Server WebSocket close (%s): code %u\n", c->rem.is_ip6 ? "IPv6" : "IPv4", code);
      server_log("  WebSocket close (%s): code %u", c->rem.is_ip6 ? "IPv6" : "IPv4", code);
    }
  } else if (ev == MG_EV_ERROR) {
    const char* error = ev_data != NULL ? (const char*)ev_data : "unknown error";
    printf("Connection error (%s, %s): %s, closing connection...\n", c->rem.is_ip6 ? "IPv6" : "IPv4", c->is_websocket ? "WebSocket" : "before WebSocket", error);
    if (!c->is_websocket) server_transport_failed(c->rem.is_ip6);
    server_log("  error (%s): %s", c->rem.is_ip6 ? "IPv6" : "IPv4", error);
    snprintf(usrs->last_connection_status, sizeof(usrs->last_connection_status),
             "Connection issue: %.70s", error);
    usrs->last_connection_intentional = false;
    c->is_closing = true;
  } else if (ev == MG_EV_CLOSE) {
    if(gdata->conn==CONNECTED)leave_profile_begin("game socket closed");
    // Still "Connecting": nothing has explained the close (a death, a
    // timeout, an error or the player leaving).
    if (strcmp(usrs->last_connection_status, "Connecting") == 0)
      strcpy(usrs->last_connection_status, "Connection issue: Closed unexpectedly");
    printf("Connection closed (%s, %s): %s\n", c->rem.is_ip6 ? "IPv6" : "IPv4", login_done ? "game started" : "before game started", usrs->last_connection_status);
    server_log("  closed%s (status: %s)", login_done ? " after the game began" : " before the game began", usrs->last_connection_status);
    ui_social_record_finish(env,false);
    gdata->closed = true;
    // The socket is gone after this: nothing may use it again.
    gdata->connection = NULL;
  }
}
