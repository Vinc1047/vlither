#ifndef UI_STREAM_PLAYER_H
#define UI_STREAM_PLAYER_H
#include <stdbool.h>
#include <stddef.h>
// The stream player of the Streamers window: the official Twitch or YouTube embed, in a WebView2 (Microsoft Edge)
// over a part of the game's window. It needs the WebView2 runtime (part of Windows 10 and 11) and the loader in
// app/res/webview; without them it says so and the stream is watched in the browser as before.
struct GLFWwindow;
enum { STREAM_PLAYER_IDLE, STREAM_PLAYER_STARTING, STREAM_PLAYER_READY, STREAM_PLAYER_FAILED };
// The player's page for a stream (platform "twitch" or "youtube", the stream's address): false for an address it
// cannot play (no channel, no video).
bool stream_player_page(const char* platform, const char* url, char* out, size_t size);
// Plays url over x, y, w, h (the game window's coordinates, as ImGui's). Called every frame the player is seen.
void stream_player_show(struct GLFWwindow* window, const char* platform, const char* url, float x, float y, float w, float h);
// Keeps the stream going out of sight this frame (something is open over its place): shown again as it was.
void stream_player_keep(void);
// The Snakeatar page shares the window's WebView. take returns an owned response.
bool stream_player_snakeatar_begin(const char* html);
void stream_player_snakeatar_close(void);
char* stream_player_snakeatar_take(void);
bool stream_player_snakeatar_ready(void);
void stream_player_ai_reply(const char* json);
// Once a frame, after the interface was built: a player not shown this frame is hidden and stopped.
void stream_player_frame(void);
int stream_player_state(void);
// The player covers the whole game window: its own fullscreen button was pressed (Esc or the button leaves it).
bool stream_player_fullscreen(void);
// Music has a separate controller and a separate playback lifecycle.
void music_player_keep_playing(struct GLFWwindow* window);
bool music_player_ready(void);
// The web view's browser process: the music's sound plays in it and the processes it started. 0 without one.
unsigned music_player_process(void);
bool music_player_failed(void);
void music_player_post(const char* json);
#endif
