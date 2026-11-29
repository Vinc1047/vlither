#ifndef UI_STREAMER_RADAR_H
#define UI_STREAMER_RADAR_H
#include <stdbool.h>
#include <stdint.h>
// Streamer Radar (developers): where a streamer is on the map, read from their live stream. A hidden, muted web view
// (WebView2, like the Streamers window's player) plays the stream; a script inside the player reads the minimap's part
// of each picture and finds the streamer's own dot on it (the brightest white blob). The game shows that place on its
// own minimap. Everything runs on the game's thread: WebView2 calls back through its window messages.
struct GLFWwindow;
enum { RADAR_OFF, RADAR_STARTING, RADAR_LOADING, RADAR_SEARCHING, RADAR_TRACKING, RADAR_FAILED };
// Where their minimap is in the picture: a corner (a square of `size` times the video's height, in from the corner),
// or anywhere (centre x as a share of the width, y of the height, side a share of the height).
enum { RADAR_CORNER_BOTTOM_RIGHT, RADAR_CORNER_BOTTOM_LEFT, RADAR_CORNER_TOP_RIGHT, RADAR_CORNER_TOP_LEFT, RADAR_CORNER_CUSTOM, RADAR_CORNERS };
// dot: the colour of the streamer's own dot on their minimap, 0xRRGGBB; -1 for slither.io's white (the default).
typedef struct { int corner; float size, x, y, custom_size; int dot; } radar_region;
enum {RADAR_DETECT_IDLE,RADAR_DETECT_SEARCHING,RADAR_DETECT_FOUND,RADAR_DETECT_FAILED};
#define RADAR_CROP 96
#define RADAR_FRAME_W 160
#define RADAR_FRAME_H 90
typedef struct {
  int state;
  int error;            // RADAR_ERROR_* when state is RADAR_FAILED or the last reading went wrong
  bool found;           // a dot in the last reading
  float x, y;           // where, -1..1 across their minimap (y down), smoothed
  float confidence;     // 0..1
  uint64_t found_ms;    // when (GetTickCount64-like milliseconds, see streamer_radar_now)
  float behind;         // seconds behind the live edge of the stream, -1 unknown
  int video_w, video_h;
  float region[4];      // the square read, as shares of the picture: x, y, width, height
  // Previews, for the window only (asked for with streamer_radar_previews): the square read, and the whole picture.
  uint32_t crop[RADAR_CROP * RADAR_CROP]; bool has_crop;
  uint32_t frame[RADAR_FRAME_W * RADAR_FRAME_H]; bool has_frame;
  // Their game server as their stream shows it ("a.b.c.d:port", read every 2 s top left, under and over their
  // minimap with Edge's text detector), when read in the last minute; can_read_server: the detector is there.
  char server[32]; bool can_read_server;
  // Their sound: RADAR_AUDIO_* (measured whether muted or not), from an analyser in the player.
  int detection;
  radar_region detected_region; // automatic minimap location, when detection is RADAR_DETECT_FOUND
  int audio;
} streamer_radar_result;
enum { RADAR_AUDIO_UNKNOWN, RADAR_AUDIO_QUIET, RADAR_AUDIO_SOUND };
enum { RADAR_ERROR_NONE, RADAR_ERROR_LINK, RADAR_ERROR_WEBVIEW, RADAR_ERROR_READ, RADAR_ERROR_NO_VIDEO };
// Starts (or switches to) a stream; false for a link it cannot play (then result.error says why).
bool streamer_radar_start(struct GLFWwindow* window, const char* platform, const char* url);
void streamer_radar_stop(void);
// The stream's sound, heard or not (muted at first; the choice holds for the session).
void streamer_radar_set_muted(bool muted);
bool streamer_radar_muted(void);
bool streamer_radar_running(void);
const char* streamer_radar_url(void);
void streamer_radar_set_region(radar_region region);
void streamer_radar_auto_detect(void);
void streamer_radar_cancel_auto_detect(void);
void streamer_radar_previews(bool crop, bool frame);
// Once a frame: sends the next reading when it is due.
void streamer_radar_tick(void);
const streamer_radar_result* streamer_radar_get(void);
uint64_t streamer_radar_now(void);
// The platform a link belongs to ("youtube", "twitch"), NULL for neither.
const char* streamer_radar_platform(const char* url);
#endif
