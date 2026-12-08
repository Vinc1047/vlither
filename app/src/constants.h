#ifndef CONSTANTS_H
#define CONSTANTS_H

#define CLIENT_VERSION 291

// 1 while what is given out is a developer build: its first start on a computer shows the developer
// notice (ui/update_ui.c). 0 for a release.
#define DEVELOPER_BUILD 1
#define MAX_NICKNAME_LEN 24
#define MAX_IPV4_LEN 19
#define MAX_SKIN_CODE_LEN 256
#define NUM_COLOR_GROUPS 42
#define NUM_DEFAULT_SKINS 66
#define NUM_ACCESSORIES 32
#define NO_ACCESSORY 255
#define BLANK_UV 40
#define WORM_EFFECT_LEN 13
#define NUM_FOOD_SIZES 17
#define NUM_PREY_SIZES 22
#define MAX_MINIMAP_SIZE 512
#define TIMEOUT 5
// Minimum seconds between socket attempts; enforced with a monotonic clock in network/connection_policy.h.
#define CONNECT_RETRY 3.333
#define PING_SAMPLE_COUNT 8
#define GOOD_PING 30
#define BAD_PING 60
#define NUM_LEADERBOARD_ENTRIES 10
// The zoom a game starts at, and keeps with Disable Zoom.
#define DEFAULT_ZOOM 1.5f
#define MAX_ZOOM_IN 10
#define MAX_ZOOM_OUT 0.025f
#define LAST_POSITION_DURATION 60

#define PI2 6.2831853f
#define PI 3.1415926f

#define USER_SETTINGS_FILE "app/res/user/user.dat"
// Which New bubbles were clicked (ui/settings.c). A fresh install starts it with a "#fresh" line.
#define SETTINGS_SEEN_FILE "app/res/user/settings-seen.cfg"

// game data constants:
#define PROTOCOL_VERSION 19
#define GD_FLXC 38
#define GD_EEZ 53
#define GD_AFC 26
#define GD_SMUC 100
#define GD_SMUC_M3 (GD_SMUC - 3)
#define GD_A64K (65536.0f / PI2)
#define GD_K64A (PI2 / 65536.0f)
#define GD_NSEP 4.5f

// render constants:
#define MAX_BOOST_INSTANCES 131072
#define MAX_FOOD_INSTANCES 131072
#define MAX_SPRITE_INSTANCES 131072
#define MAX_PREYS 2048

// hotkeys:
#define MAX_HOTKEY_DESC_LENGTH 64
#define HOTKEY_HUD 0
#define HOTKEY_SHOW_NAMES 1
#define HOTKEY_BIG_FOOD 2
#define HOTKEY_ASSIST 3
#define HOTKEY_BOT 4
#define HOTKEY_MENU 5
#define HOTKEY_RESTART 6
#define HOTKEY_QUIT 7
#define NUM_HOTKEYS 8

typedef enum conn_status {
  DISCONNECTED = 0,
  CONNECTING = 1,
  CONNECTED = 2
} conn_status;

typedef enum screen {
  TITLE_SCREEN = 0,
  SKIN_EDITOR = 1,
  PLAYING = 2,
  SETTINGS = 3,
  SKIN_REPOSITORY = 4,
  COMMUNITY_BOARDS = 5 /* the Community Leaderboards page (title_screen.c) */
} screen;

typedef enum font_size {
  FONT_SIZE_SMALL,
  FONT_SIZE_REGULAR,
  FONT_SIZE_LARGE,
  // Smaller than Small. Added last, so the sizes saved in older settings keep their meaning.
  FONT_SIZE_VERY_SMALL,
  // Larger than Large, the top of the UI Render Scale slider.
  FONT_SIZE_VERY_LARGE,
  // The far ends: two below Very Small and one above Very Large.
  FONT_SIZE_MICROSCOPIC,
  FONT_SIZE_NANOSCOPIC,
  FONT_SIZE_IM_BLIND,
  NUM_FONT_SIZES
} font_size;

// The look of the menus, the windows and the in-game HUD, picked with the title screen's Layout button.
typedef enum layout_style {
  LAYOUT_SOCIAL,   // Vlither-Social's own (the default, and what older settings files get)
  LAYOUT_CLASSIC,  // as vlither 1.6 had it
  LAYOUT_NTL,      // after the NTL mod for slither.io
  LAYOUT_STYLES
} layout_style;

#endif
