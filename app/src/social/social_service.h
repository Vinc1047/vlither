/*
 * File:   app/src/social/social_service.h
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - social snapshot types and command numbers; keep action numbers in step with the backend
 */
#ifndef SOCIAL_SERVICE_H
#define SOCIAL_SERVICE_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <time.h>
#include "../constants.h"
// A Top Scores record the backend flagged (backend rivalless.go, bots.go): [BOTTED], made while its server was
// flooded with bots, with that flood; [RIVALLESS], made mostly without rivals, with what its game saw: each
// stretch without rivals (score from and to), the points made with and without them, the server's players then,
// the best 5th place, the rules met (SCORE_RULE_*), the snakes seen and how many were bots, and who read the
// server (1 an observer, 2 the player's own game). record: what a developer approves (SOCIAL_APPROVE_SCORE).
#define SCORE_FLAG_SPANS 6
#define SCORE_FLAG_NAMES 12
enum { SCORE_RULE_FEW = 1, SCORE_RULE_BOTS_90 = 2, SCORE_RULE_BOTS_99 = 4, SCORE_RULE_EMPTY_TOP5 = 8 };
typedef struct score_flags { bool botted, rivalless, has_rivals, proof, bot_unsure; /* proof: one was captured (score_proof_want) */ char record[96], name[32], server[32]; int score; long long at;
  /* [AI CONTROLLED] (AI_TRAINING.md): the points from 5k on that the trained AI made, and the player's. */
  bool ai_controlled; int ai_points, ai_player_points;
  long long flood_start, flood_end; int flood_peak, flood_name_count; char flood_names[SCORE_FLAG_NAMES][MAX_NICKNAME_LEN + 1];
  int alone, with, span_count, span_from[SCORE_FLAG_SPANS], span_to[SCORE_FLAG_SPANS], snakes, bots, players_min, players_max, fifth, rules, sources;
  /* The flood's most of one name within 10 s and the server's players before and during it (0 unknown); the fewest
     leaderboard entries seen without rivals (-1 not told). */
  int flood_peak_recent, flood_players_before, flood_players_peak, top_min; } score_flags;
// The server allows 512 accounts; one more entry holds the STAFF contact.
#define SOCIAL_USERS 513
#define SOCIAL_DIRECTORY_USERS 8192
#define SOCIAL_DIRECTORY_HASH 16384
#define SOCIAL_TEAMS 32
// A clan banner in pixels. Smaller ones from before are enlarged to it as they arrive.
#define SOCIAL_BANNER_W 512
#define SOCIAL_BANNER_H 128
#define SOCIAL_MEMBERSHIPS 256
#define SOCIAL_REQUESTS 128
// The latest page of every chat, and up to 2048 (a VIP member's history) of the one being scrolled back through.
#define SOCIAL_MESSAGES 4096
#define SOCIAL_NOTIFICATIONS 256
#define SOCIAL_SKINS 128
#define SOCIAL_TEXT 384
// A reply's quote: the start of the original, 100 characters at most (backend replyPreviewChars), with an ellipsis.
#define SOCIAL_REPLY_TEXT 416
// Different reaction emojis on one message, at most (backend reactionLimit).
#define SOCIAL_REACTIONS 24
#define SOCIAL_BLOCKS 512
#define SOCIAL_MUTES 192
#define SOCIAL_REPORTS 128
// Custom snake tags: the tags one snapshot carries, the invitations to them, and the tagged snakes on the game server.
#define SOCIAL_TAGS 256
#define SOCIAL_TAG_INVITES 128
#define SOCIAL_GIFTS 128
#define SOCIAL_WORN_TAGS 256
typedef uint32_t social_id;
typedef struct social_achievement_definition {char id[48],title[96],description[160],kind[16];int tier,target,seconds;} social_achievement_definition;
typedef struct social_achievement {social_id id,user;char definition[48];int progress,up,down,my_vote;time_t unlocked;bool activity,revoked;} social_achievement;
typedef struct social_play_request {social_id id,requester,recipient;char server[32];time_t created,expires,connect_by;int status;} social_play_request;
// wrong: the games this member joined on servers other than the host's (11 leave the party).
typedef struct social_party_member {social_id user;time_t lobby_since;bool joining;int wrong;} social_party_member;
// A party invitation (backend party_invites.go). status: 0 pending, 1 joined, 2 rejected, 3 expired, 4 cancelled, 5 void.
typedef struct social_party_invite {social_id id,party,inviter,invitee;char server[32];time_t created,expires,resolved;int status;} social_party_invite;
#define SOCIAL_PARTY_MEMBERS 31
#define SOCIAL_PARTY_INVITES 64
// A host this player may not ask to Play Together before until (after a Reject).
typedef struct social_play_cooldown {social_id host;time_t until;} social_play_cooldown;
// open: made with Create a Party; cap: the joiners its host allows (0: the tier's), limit: the joiners it may hold now;
// is_public: Play Together requests join at once; any_invite: members invite too; destroy: ends when its host leaves.
typedef struct social_party {social_id id,host;char server[32],previous[32];social_party_member members[SOCIAL_PARTY_MEMBERS];size_t member_count;bool open,is_public,any_invite,destroy;int cap,limit;
  // The host's Streamer Radar, passed to the party (backend party_cards.go): the streamer and the dot (0..1) on their
  // minimap, when it came (0: none).
  char radar_platform[12],radar_channel[64];double radar_x,radar_y;time_t radar_at;} social_party;
typedef enum social_role { SOCIAL_MEMBER, SOCIAL_ADMIN, SOCIAL_CREATOR } social_role;
typedef enum social_channel { SOCIAL_GLOBAL, SOCIAL_TEAM, SOCIAL_DM, SOCIAL_STAFF, SOCIAL_TICKET, SOCIAL_REGIONAL, SOCIAL_PARTY } social_channel;
// SOCIAL_PARTY: the chat of the player's party, target the party's id (backend party_chat.go, partychat=1).
typedef enum social_request_type { SOCIAL_FRIEND_REQUEST, SOCIAL_APPLICATION, SOCIAL_INVITATION, SOCIAL_ADMIN_APPLICATION, SOCIAL_DEVELOPER_APPLICATION /* only developers are sent these */, SOCIAL_DEV_FEATURE_REQUEST /* feature: which one; developers and the one asking are sent it */, SOCIAL_HANDLE_REQUEST /* handle: the one asked for; community admins and the one asking are sent it */, SOCIAL_CLAIM_REQUEST /* team_id: the reserved account claimed; community admins and the one asking are sent it */, SOCIAL_PARTNER_REQUEST /* reason: why; community admins and the one asking are sent it */, SOCIAL_IDENTIFIER_REQUEST /* handle: an extra snake name asked for; community admins and the one asking are sent it */, SOCIAL_CLAN_CLAIM_REQUEST /* team_id: the clan asking, clan: the claimable clan of Top Clans; community admins and the one asking are sent it */ , SOCIAL_REGION_REQUEST /* feature: requested region; administrators review */,SOCIAL_CLAN_TAG_REQUEST, SOCIAL_LINK_REPORT_REQUEST /* link, subject_id: who posted it, message_id: its chat message (0 elsewhere); moderators and the one reporting are sent it */, SOCIAL_PARTNER_INSTANT_REQUEST /* ticket_id: a scheduled partner redemption whose instant payment is asked for; developers decide (backend partner_payout.go) */ } social_request_type;
typedef enum social_notice_type { SOCIAL_NEW_DM, SOCIAL_NEW_FRIEND_REQUEST, SOCIAL_NEW_APPLICATION, SOCIAL_NEW_INVITATION, SOCIAL_REMOVED, SOCIAL_SUSPENDED, SOCIAL_PROMOTED, SOCIAL_DEMOTED, SOCIAL_FRIEND_ACCEPTED, SOCIAL_REPORT_NOTICE, SOCIAL_REGISTRATION_NOTICE, SOCIAL_MUTE_NOTICE } social_notice_type;
typedef enum social_private_field {
  SOCIAL_HIDE_ONLINE=1, SOCIAL_HIDE_SERVER=2, SOCIAL_HIDE_SCORE=4,
  SOCIAL_HIDE_KILLS=8, SOCIAL_HIDE_STATS=16, SOCIAL_HIDE_TEAMS=32, SOCIAL_HIDE_SESSION=64,
  SOCIAL_ALLOW_FRIEND_TRACKING=128,SOCIAL_SHARE_MILESTONES=256,SOCIAL_STREAMER_MODE=512,SOCIAL_SHOW_ADMIN_STATUS=1024,SOCIAL_DISABLE_PLAY_TOGETHER=2097152,SOCIAL_SHARE_ACHIEVEMENTS=4194304,SOCIAL_HIDE_COUNTRY=8388608,SOCIAL_HIDE_LIKES=16777216 /* others are not told what this player likes: they are "Someone" in the like log */,SOCIAL_USE_CLAN_GAME_NAME=33554432,SOCIAL_ENFORCE_DISPLAY_NAME=67108864,SOCIAL_HIDE_BRIDGE=134217728 /* this player's Global chat messages are not posted on Discord (backend chat_bridge.go) */,SOCIAL_HIDE_GAME_CLIENT=268435456 /* scores do not show which client they were played with (backend game_client.go) */,SOCIAL_HIDE_WINNER=536870912 /* "Show me in public winner lists and leaderboards" is off: Anonymous (backend chest_extras.go) */,SOCIAL_HIDE_CLAN_BADGES=1073741824 /* only clanmates see this player's clan achievement badges (backend clan_achievements.go) */,SOCIAL_HIDE_ALL=127
} social_private_field;
typedef struct social_profile {
 char game_id[33];bool game_died;int64_t game_seconds;
  social_id id; char name[64], handle[32]; float avatar_color[3]; bool online;
  char server[32]; time_t session_started;
  char country[3]; // ISO code the server resolved from the connection; empty when hidden.
  // Extra snake names the player is credited for (A7, "aka"); none when they keep snake names private.
  char aka[3][32];int aka_count;
  int kills, score, best_score, total_kills, best_kills, deaths, battledome_kills, battledome_deaths; int64_t longest_session, total_play_time, battledome_time;
  // How many games scored at least 50 000, 100 000 and 300 000 (the Player Ranking's 50k+, 100k+, 300k+).
  int score_50k, score_100k, score_300k;
  // When a player shown as offline was last online; 0 when that is not told (online, or hidden).
  int64_t last_online;
  unsigned int hidden_fields;
  social_id active_team_id;
  bool ready,verified,achievements_revoked; int community_role; /* 1 moderator, 2 admin, 3 developer (every power an admin has, and above them) */ time_t created_at,position_at;
  social_id snake_id; float x,y,map_radius;
  char accepted_policy[64],snake_name[64],ban_reason[128];time_t ban_until;social_id ban_actor;
  // A VIP member's animated profile picture: a GIF's address, loaded as the GIFs of the chats are. "" for none.
  char avatar_gif[256];
  // A VIP member's profile banner: "upload:" and the hash of the still one and of its animation ("" for none),
  // loaded when the profile is shown (gif_ui.inc); its colour and whether that is shown.
  char banner[24],banner_gif[24],banner_color[8];bool banner_use_color;
  // A verified player's profile accent, the background of their profile: "#rrggbb x y;#rrggbb x y" (where each
  // colour starts, in hundredths of the width and height), "" for none.
  char accent[40];
  uint32_t avatar[4096];uint64_t avatar_hash;bool has_avatar,friend_tracking,share_milestones,bot_mode,stream_link_revoked,anonymous,vip;
  bool no_links; // a moderator took link permission away: this player's links show as plain text (backend links.go)
  char name_color[8]; // an SVIP member's name colour in chats, "#rrggbb", "" for the level's own (backend nameColor)
  int vip_level; // backend vipLevel: 1 VIP ... 7 SVIP 3 while VIP runs, 0 without (or an older backend)
  int vip_glow; // the VIP diamond's look (backend vipGlow): 3 permanent (neon), 2 more than 7 days left, 1 bare; 0 older backends
  bool ai_controlled; // presence only: the trained AI steers (AI Training's AI Controlled)
  // Presence only, from a partner's client (backend partner_stream.go): window focused, seconds since real input,
  // injected inputs since the last report.
  bool stream_check,stream_focused;int stream_idle,stream_injected;
  // Only in a presence report: what the game sees of its server, for telling one without rivals (backend rivalless.go):
  // its total players, the live snakes on the screen and how many are bots, the top ten's 5th score (-1: not heard yet).
  int server_players,seen_snakes,seen_bots,fifth_score;
  // Also only in a presence report: how many entries its leaderboard shows (0: not heard yet).
  int top_count;
  // The best score was flagged: why, for the warning next to it.
  bool has_best_flags;score_flags best_flags;
  // The badges of last week's champions: the first of a region's Player Ranking, and of the global one.
  bool region_champion,global_champion;unsigned dev_features;
  // Incognito play: the real skin and cosmetic, for those allowed to see the player in a game (the real name is snake_name).
  bool incognito;int real_default_skin,real_accessory;char real_skin[257];
  // Clan signals: 1 Help me!, 2 Come Here, 3 Danger, 4 Fake Detected, 5 Attack. signal_at is the server's time of the latest one; signal_token marks one press when reporting.
  // signal_target: the snake a reported Fake Detected or Attack names.
  int signal;long long signal_at,signal_token;social_id signal_target;
  bool interaction_client;
  int interaction_kind;
  long long interaction_token;
  social_id interaction_sticker; // sent only with kind SOCIAL_INTERACTION_STICKER
  // The game server of the clan event this player has joined, "" when in none.
  char event_server[32];
  // Only in a report: this client saw a top ten made up of clanmates alone.
  bool domination;time_t active_changed;
  // Linked channels, shown as badges: a Twitch login, and for YouTube "channel/<id>" or "@handle". Empty when none or hidden.
  char twitch[32],youtube[64];
  // The continent the player chose (SOCIAL_REGION_*), 0 for none. A player with a region receives the
  // global chat of that region alone, and their All Users list holds that region's players.
  int region;
  // DM Permissions: who may write to this player privately. 0 everyone; else bits SOCIAL_DM_FRIENDS and SOCIAL_DM_CLAN; SOCIAL_DM_NOBODY alone is nobody.
  int dm;
  // The custom snake tag the player wears, 0 for none. Told for the viewer's own profile only.
  social_id tag;
  // A Discord dummy (backend chat_bridge_inbound.go): a member of the Discord server whose #global-chat messages
  // come into Global chat, shown with a DISCORD tag. Their Discord username, when they joined the server, booster,
  // Discord level, their roles (name and colour, highest first), the Vlither account they linked (0 none), and
  // whether staff muted them in Vlither.
  bool discord,discord_booster,discord_muted;char discord_user[24],discord_username[40],discord_avatar[40] /* picture hash, "" from older servers */;int64_t discord_joined;int discord_level;social_id discord_linked;
  int discord_role_count;char discord_roles[8][36];uint32_t discord_role_colors[8];
  int decorations[4], decoration_colors[4][2];
  int decoration_ids[4]; // the equipped decorations' IDs, for Decoration Studio designs (backend decoration_studio.go)
} social_profile;
enum { SOCIAL_DM_EVERYONE=0, SOCIAL_DM_FRIENDS=1, SOCIAL_DM_CLAN=2, SOCIAL_DM_NOBODY=4 };
enum { SOCIAL_REGION_NONE, SOCIAL_REGION_AFRICA, SOCIAL_REGION_ASIA, SOCIAL_REGION_EUROPE, SOCIAL_REGION_NORTH_AMERICA, SOCIAL_REGION_SOUTH_AMERICA, SOCIAL_REGION_OCEANIA, SOCIAL_REGIONS };
// A clan emoji (backend clan_emojis.go): written <:name:id> in a message, its 64 x 64 PNG loaded by hash. team: its
// clan; tag: that clan's tag (search results only).
// A sticker (backend stickers.go): mine when it is in the player's list, own when they made it, fav when starred.
#define SOCIAL_STICKERS 160
typedef struct social_sticker { social_id id,owner; char name[33],hash[17]; bool animated,is_public,removed,mine,own,fav; } social_sticker;
enum { SOCIAL_STICKER_MAKE=1, SOCIAL_STICKER_SAVE=2, SOCIAL_STICKER_DROP=3, SOCIAL_STICKER_PUBLIC=4, SOCIAL_STICKER_PRIVATE=5, SOCIAL_STICKER_STAFF_REMOVE=6, SOCIAL_STICKER_FAVORITE=7, SOCIAL_STICKER_UNFAVORITE=8 };
#define SOCIAL_CLAN_EMOJIS 64
#define SOCIAL_EMOJI_REFS 128
enum { SOCIAL_EMOJI_ADD=1, SOCIAL_EMOJI_RENAME=2, SOCIAL_EMOJI_PUBLIC=3, SOCIAL_EMOJI_PRIVATE=4, SOCIAL_EMOJI_DELETE=5, SOCIAL_EMOJI_ALL_PUBLIC=6, SOCIAL_EMOJI_ALL_PRIVATE=7 };
typedef struct social_clan_emoji { social_id id,team; char name[33],hash[17],tag[15]; bool is_public; } social_clan_emoji;
#define SOCIAL_CLAN_DECORATIONS 64
typedef struct social_team { social_id id; char name[64],tag[15],track_tags[48]; bool members_can_invite;
  // Allow Standalone off (backend clan_tag_rules.go): the display tag, and per trigger tag slot (bit 0 slot 1). Tags under
  // SOCIAL_CLAN_TAG_STANDALONE_MIN characters are always brackets only.
  bool tag_bracket;int track_bracket;
  bool pending_review;
  bool private_clan,hide_members;social_id owner;int member_count;
  // The claimable clan it took over (one at most), and whether everybody sees its Insights.
  char claimed_tag[15],claimed_name[64];bool reveal_insights,public_cards;
  // Its region (SOCIAL_REGION_*), chosen when it was made and never changed; 0 for a clan from before regions.
  int region;
  // The clan store: donated points not yet spent, member slots bought, and how many members it may have (0 from an older server).
  // Points come in halves, the stash too.
  double stash;int slots,member_limit;
  // Sent to the clan's members: the ten who donated the most, the largest first.
  struct{social_id user;double points;} donors[10];int donor_count;
  // Sent to the clan's members: what was bought from the store, the oldest first. item 1: member slots.
  struct{social_id by;long long at;int item,amount,cost;} purchases[30];int purchase_count;
  uint32_t icon[4096],banner[SOCIAL_BANNER_W*SOCIAL_BANNER_H];uint64_t icon_hash,banner_hash; bool has_icon,has_banner;
  // The banner's colour ("#rrggbb", "" for none) and whether it is shown instead of the picture.
  char banner_color[8];bool banner_use_color;uint32_t tag_color;bool has_tag_color;
  char skin[MAX_SKIN_CODE_LEN+1]; // the clan's official skin code, "" for none
  // Every skin the clan holds (skin is the first of them), and how many it may hold: one, plus the slots bought.
  char skins[5][MAX_SKIN_CODE_LEN+1];int skin_count,skin_limit;
  // The break between the clan's events in hours (4, or 3 once the hour off was bought; 0 from an older server),
  // and the earliest moment its next event may start (0 when it has held none).
  int event_pause_hours;long long next_event_at;
  // Sent to the clan's members: its emojis, how many it may hold and the stash points the next slot costs (0: none left).
  social_clan_emoji emojis[SOCIAL_CLAN_EMOJIS];int emoji_count,emoji_limit,emoji_slot_cost;
  // Its level (backend clan_levels.go; 0 from an older server), all its XP, the last day's, and the XP its level took
  // and the next one takes (0 at the top level).
  int level;long long xp,last_xp,level_xp,next_xp;
  // The last 7 counted days (oldest first), for the clan's members: XP, clean games, their points and players.
  struct{long long day,xp,score;int games,players;} xp_days[7];int xp_day_count;
  // Its Discord clan chat bridge (backend discord_clan_bridge.go), sent to its owner and admins only: status "pending",
  // "active" or "paused" ("" for none), the Discord server's and channel's names, since when, and who last changed it.
  // "pending" waits for an owner or admin to Accept or Deny it here; bridge_requested_by asked for it in Discord.
  char bridge_status[12],bridge_server[100],bridge_channel[100];long long bridge_since;social_id bridge_by,bridge_requested_by;
  // Clan decorations (backend clan_decorations.go): what it wears of each kind, shaped like a profile's (decorations are
  // the templates), and, for its members, the ones it owns.
  int equipped_decorations[4],decorations[4],decoration_colors[4][2],decoration_ids[4];
  int decoration_stock[SOCIAL_CLAN_DECORATIONS];int decoration_stock_count;
} social_team;
// suspended_until: 0 = active, -1 = indefinite, otherwise UTC expiration.
typedef struct social_clan_marker { social_id team_id,user_id; unsigned color; int kind; char emoji[64]; uint64_t image_hash; bool has_image; uint32_t image[32*32]; } social_clan_marker;
typedef struct social_membership { social_id team_id, user_id; social_role role; time_t suspended_until; } social_membership;
typedef struct social_friendship { social_id first, second; } social_friendship;
// Developer features: still being tried out. Community developers have them all; anyone else has those a
// developer gave them, as the bit (1 << (feature - 1)) of their profile's dev_features.
#define SOCIAL_DEV_FEATURE_REVERSE_STEERING 1
#define SOCIAL_DEV_FEATURE_NTL_TAGS 2
#define SOCIAL_DEV_FEATURE_STEERING_ADJUSTMENT 3
#define SOCIAL_DEV_FEATURE_CLASSIC_LOOK 4
typedef struct social_request { social_id id, actor_id, recipient_id, team_id; social_request_type type; time_t created_at; int feature; char handle[32];
  char reason[404]; /* a partner request's: why the player asks */ char tags[48],tags_before[48];social_id clan; /* a clan claim's: the claimable clan */
  bool bracket; /* a clan tag request's: the slot asked to be brackets only */
  char link[520];social_id subject_id,message_id; /* a link report's (backend links.go) */
  social_id ticket_id; /* an instant payment request's redemption ticket */ } social_request;
// A censored word of a text (backend chat_censor.go): its bytes. The text keeps the word; the client stars it.
typedef struct social_censor { int start, length; } social_censor;
#define SOCIAL_CENSORED 16
// read is scoped to the signed-in viewer, not a sender read receipt.
typedef struct social_message { social_id id, sender_id, target_id; social_channel channel; time_t created_at; char text[SOCIAL_TEXT]; bool read, system_localized;
  social_id achievement;
  // The Clip Repository clip this message shares (clip.key "" for none): enough to draw its card.
  struct {char key[12],title[84],victim[40];float seconds;int score,width,height;social_id owner;} clip;
  // The snake tag invitation this message carries (see social_tag_invite), 0 for none.
  social_id tag_invite;
  // The gift this message carries (see social_gift), 0 for none.
  social_id gift;
  // A shown-off chest (backend chests.go), kind 0 for none. opened: a shared opening, its squares and hits; the squares
  // themselves are in social_snapshot.chest_shares (by message ID).
  struct {int kind,tier,count,squares,hits,best;bool opened;} chest_card;
  social_id sticker; // the sticker this message is (backend stickers.go), 0 for none
  // The picture this message is (backend chat_images.go; name "" for none): its file name, size and when it is deleted.
  struct {char name[96];int width,height;time_t expires;} image;
  // The voice message this message is (backend chat_voice.go; name "" for none): its MP3 file's name, its length in
  // milliseconds, its waveform (40 hex digits, 0 silent to f loudest) and when it is deleted.
  struct {char name[80];int duration;char wave[44];time_t expires;} voice;
  struct {social_id user;int start,length;} mentions[16];size_t mention_count;
  // The message this one replies to (backend replies.go), as its quote shows it now; reply.id 0 for none. kind: ""
  // text, "gif", "gift", "clip", "tag", "achievement". deleted: the original is gone (the reply stays).
  struct {social_id id,sender;char kind[12],text[SOCIAL_REPLY_TEXT];bool deleted;social_censor censor[SOCIAL_CENSORED];size_t censor_count;} reply;
  // Its censored words (backend chat_censor.go; asked for with censor=1).
  social_censor censor[SOCIAL_CENSORED];size_t censor_count;
  // The effect a VIP sender gave the whole message (backend chat_effects.go), "" for none.
  char effect[16];
  // The language the message seems to be in (backend language_detect.go: "en", "pt", "es"...), "" when not known.
  char lang[8];
  // When its author last edited it (backend message_edit.go), 0 never: it shows "(edited)".
  time_t edited;
  // A shared party (backend party_cards.go) as it is now: 0 id for none. state: "open", "full", "closed".
  struct {social_id id,host;int count,limit;char state[8],server[32],following[64],platform[12];bool music_room;} party_card;
  // A shared music room (backend music_invites.go) as it is now: 0 id for none. state: "open", "full", "closed".
  struct {social_id id,host;int listeners,limit;char state[8],name[64],title[160],host_handle[40];bool inside;} music_card;
  // A shared game config or skin (backend config_cards.go): empty hash / code for none.
  struct {char hash[65],name[49];} config_card;
  struct {char code[256],name[49];int accessory,users,likes;social_id item,author;} skin_card; // users/item/author/likes: backend skin_card_users.go
  // Its reactions (backend reactions.go): each emoji, how many reacted with it, whether the viewer did, and the first
  // few who did (users, user_count of them).
  struct {char emoji[48];unsigned count;bool mine;social_id users[3];unsigned user_count;} reactions[SOCIAL_REACTIONS];size_t reaction_count;
  // The newest reaction added to it (backend reactions.go lastReact): who, which emoji and when (0 none), for
  // "X reacted with ❤️" in the chat list.
  struct {social_id user;char emoji[48];time_t at;} last_react;
  // Who really sent a STAFF message (backend staff_send.go), sent to administrators and developers only; 0 otherwise.
  social_id staff_actor;
  // Separate from the viewer's unread flag: recipient acknowledgments.
  unsigned read_by, read_total; bool recipient_read,delivered,system,moderation;
  social_id readers[SOCIAL_USERS];size_t reader_count;
} social_message;
typedef struct social_notification {
  social_id id, recipient_id, actor_id, team_id, related_id; social_notice_type type;
  time_t created_at; bool read; char payload[128];
  // Bad news of the "no" kind: a skin denied, a ticket closed unresolved, a clan or a request declined.
  bool denied;
} social_notification;
// A notification a community admin sent to many players at once. color: 0 blue, 1 red, 2 green, 3 orange,
// 4 purple. The rewards (a bonus to the best score, the total kills, the play time in minutes, VIP membership)
// are the viewer's to claim once. mine: addressed to the viewer; an admin is sent the others too, with the
// audience (0 everyone, 1 chosen players, 2 clan admins, 3 VIP members, 4 verified, 5 unverified, 6 clan owners)
// and the counts.
// Admins are sent every notice sent (the moderator list groups them by date), players only their own.
#define SOCIAL_ANNOUNCEMENTS 512
#define SOCIAL_RANKERS 60
#define SOCIAL_OBSERVERS 512
// Reserved accounts: made by the community admins for players without the client, credited with what the
// observers see of their snake names (triggers), and claimed by a player who signs up ("Is this you?").
#define SOCIAL_RESERVED 1024
// The Partner Program's shop, as the backend's partnerOffers: coins for US cents, how often (0 any number of
// times), best value first.
#define SOCIAL_PARTNER_OFFERS 5
static const struct { int coins, cents, limit; } social_partner_offers[SOCIAL_PARTNER_OFFERS] = {{500, 5000, 1}, {50, 500, 1}, {150, 1000, 3}, {100, 500, 2}, {10, 25, 0}};
#define SOCIAL_RESERVED_TRIGGERS 8
typedef struct social_reserved { social_id id; char name[32], base_name[32] /* as an admin typed it; name is "TAG - base_name" of its latest clan */; char triggers[SOCIAL_RESERVED_TRIGGERS][32]; int trigger_count, region;
  int kills, deaths, best_score, score_50k, score_100k, score_300k; int64_t play_time; time_t created_at;
  bool claimed; /* the viewer's own claim of it is waiting */
  bool banned; /* banned from activities by an admin (SOCIAL_BAN_RESERVED) */
  bool static_name; /* Static Name: kept as typed, without the automatic clan tag of its latest clan game */
  bool has_best_flags; score_flags best_flags; /* the best score was flagged */ } social_reserved;
// The handle a player without an account is shown under; the server lets no account take it.
#define SOCIAL_UNKNOWN_HANDLE "Unknown"
// A new handle has at most so many characters; longer ones from before stay.
#define SOCIAL_HANDLE_LIMIT 12
#define SOCIAL_ANNOUNCEMENT_COLORS 5
#define SOCIAL_ANNOUNCEMENT_AUDIENCES 7
#define SOCIAL_ANNOUNCEMENT_CLAN_OWNERS 6
// One clan mail: its stash points, claimed once by any of the clan's admins (stash_claimed_by), and whether the
// player may claim it. kind: 1 a ranking reward, 2 a completed event.
#define SOCIAL_CLAN_MAILS 128
typedef struct social_clan_mail { social_id id, team_id, stash_claimed_by, event_id; time_t created_at, stash_claimed_at; int kind, stash; bool can_claim; char title[96], text[SOCIAL_TEXT]; } social_clan_mail;
// A Notice Board notice (backend notice_board.go): its title and text in English, Portuguese and Spanish (index 0, 1,
// 2 as SOCIAL_NOTICE_LANG_*; "" where none was written), newest first.
#define SOCIAL_BOARD_NOTICES 16
enum { SOCIAL_NOTICE_LANG_EN, SOCIAL_NOTICE_LANG_BR, SOCIAL_NOTICE_LANG_CL, SOCIAL_NOTICE_LANGS };
// clients/targets: who it is for (backend notice_board.go), bits of SOCIAL_NOTICE_CLIENT_NAMES/SOCIAL_NOTICE_TARGET_NAMES,
// 0 for every client/everyone; not_for_you: shown only because the viewer is staff (never a popup or unseen).
typedef struct social_board_notice { social_id id, author; time_t created, edited; char title[SOCIAL_NOTICE_LANGS][128], text[SOCIAL_NOTICE_LANGS][1600]; unsigned clients, targets; bool not_for_you; } social_board_notice;
#define SOCIAL_NOTICE_CLIENT_NAMES {"pc","web-pc","web-mobile","extension","apk"}
#define SOCIAL_NOTICE_TARGET_NAMES {"everyone","clan-admins","clan-owners","verified","vip","vip-permanent","admins","developers"}
typedef struct social_announcement {
  social_id id, sender_id; time_t created_at; char title[64], text[SOCIAL_TEXT];
  int color, audience, score, kills, minutes, recipients, claims; bool vip, mine, claimed;
  bool completed; // for admins: every recipient who still has it took its rewards (never for one sent to everyone)
  // More rewards: clan points of the player's own (to donate), points for the stash of the clans they own
  // (clan owners only), and an achievement of the catalog, by its id.
  int points, stash, vip_items; char achievement[48];
  int quest_points; // quest points of the player's own (for the Rewards store): weekly and monthly rewards, top clips
  bool partner; // an official partnership with a partner code; only developers send it
  int partner_coins; // Partner Coins added to what the player can redeem; only developers send them
  int weekly_partner_halves;
  bool removal; // negative amounts, taken from the recipients when it was sent: drawn in red, nothing to claim
  int decorations[8], decoration_count; // profile decorations or packs one of each is given (backend announcements.go)
  bool undone, undoable;
} social_announcement;
typedef struct social_skin {
  social_id id, creator_id; char name[64], code[MAX_SKIN_CODE_LEN + 1]; time_t created_at;
  int upvotes, downvotes; double popularity; int my_vote;
  // Cosmetics saved with it (backend skin_usage.go): an accessory (-1 none), a public tag (0 none) or an NTL MOD
  // tag (-1 none); and how many players use it.
  int accessory, ntl_tag, users; social_id tag;
} social_skin;
// A custom snake tag: a 64 x 64 picture that hangs on a rope behind a snake's head.
// access: who may add it from the repository, 0 everyone, else bits SOCIAL_TAG_FRIENDS and SOCIAL_TAG_CLAN.
// private_tag: not in the repository, added by invitation only. deleted: its author removed it; it is still sent,
// without a picture, to those who have it in their list. held: in the viewer's list. can_add: the viewer may add it.
// users: how many players have it in their list.
enum { SOCIAL_TAG_EVERYONE=0, SOCIAL_TAG_FRIENDS=1, SOCIAL_TAG_CLAN=2, SOCIAL_TAG_PRIVATE=8 };
// The tags a player may keep in their list, their own not counted.
#define SOCIAL_TAG_LIST 10
#define SOCIAL_TAG_LIST_VIP 100
typedef struct social_snake_tag {
  social_id id, creator_id; char name[32]; time_t created_at; int access, users;
  bool private_tag, deleted, held, can_add, has_picture; uint32_t picture[4096]; uint64_t picture_hash;
  // pending: an upload that waits for a community admin; sent to its author and the admins only.
  bool pending;
  // An upload waiting that, once approved, takes the place of this tag of its author's (0: a slot of its own).
  social_id replaces;
  // A permanent VIP member's animated tag: "upload:" and its hash (loaded from /v1/tag-gif), "" for a still one.
  char animated[24];
  // How it hangs, set by its author: turned by rotation degrees, scale percent of the usual size, its centre
  // distance tenths of a body width behind the head. Always the real values (the usual ones are 0, 100, 34).
  int rotation, scale, distance;
  int upvotes, downvotes, my_vote;
} social_snake_tag;
#define SOCIAL_TAG_SCALE 100
#define SOCIAL_TAG_DISTANCE 34
// An invitation to add a tag, carried by a chat message: limit players may redeem it, used have, redeemed: the viewer did.
typedef struct social_tag_invite { social_id id, tag_id, creator_id; int limit, used; bool redeemed; } social_tag_invite;
// Gifts (backend gifts.go): items and points: VIP for 7 days, 30 days or for good, quest points, clan points.
enum { SOCIAL_ITEM_VIP7=1, SOCIAL_ITEM_VIP30, SOCIAL_ITEM_VIP_PERMANENT, SOCIAL_ITEM_QUEST_POINTS, SOCIAL_ITEM_CLAN_POINTS, SOCIAL_ITEM_TAG_SLOT };
// Level passes: SOCIAL_ITEM_VIP_PASS+level, 21 VIP ... 27 SVIP 3 (backend vip_levels.go itemVIPPass).
#define SOCIAL_ITEM_VIP_PASS 20
// A gift in a chat: claims of each (a VIP gift: one VIP item each; a points gift: points each), how many are left,
// whether the viewer claimed it, and the newest claimers' handles.
#define SOCIAL_DECORATIONS 256
enum { SOCIAL_DECORATION_FOR_BOTH, SOCIAL_DECORATION_FOR_PLAYERS, SOCIAL_DECORATION_FOR_CLANS };
typedef struct social_decoration {
  int id, category, variant, currency, price, requirement, count, fresh, palette[2];
  int target; // SOCIAL_DECORATION_FOR_*: who may wear it (backend clan_decorations.go)
  int tier; // 1 Common .. 4 Legendary (backend decoration_pricing.go), 0 from older servers
  int clan_price; // what a clan pays from its stash, 0 from older servers (then price)
  bool available, can_buy, designed;
  bool vip_locked; // a VIP frame or set item held while VIP is not running (backend vipItemLocked)
  char name[161];
} social_decoration;
// A pack (backend decoration_studio.go): a whole profile set, one decoration per category (0 for none).
#define SOCIAL_DECORATION_PACKS 64
typedef struct social_decoration_pack {
  int id, items[4], currency, price, requirement;
  bool can_buy;
  char name[161], description[401];
} social_decoration_pack;
typedef struct social_gift {
  social_id id, sender_id; int kind, each, claims, left; bool sponsored, ended, mine; char note[404], decoration_name[161]; bool can_claim;
  time_t created_at, expires_at; struct {social_id id;char handle[33];} claimers[10]; size_t claimer_count;
} social_gift;
// Chests (backend chests.go): kinds VIP, Coin, Avatar, Card, Profile, Packs; tiers Bronze, Silver, Gold, Diamond.
enum { SOCIAL_CHEST_VIP=1, SOCIAL_CHEST_COIN, SOCIAL_CHEST_AVATAR, SOCIAL_CHEST_CARD, SOCIAL_CHEST_PROFILE, SOCIAL_CHEST_PACK, SOCIAL_CHEST_KINDS=SOCIAL_CHEST_PACK };
#define SOCIAL_CHEST_ITEMS 200
// One reward: kind an item kind (SOCIAL_ITEM_*), a decoration ID or a pack ID; rarity 0-3; chest its chest in the batch;
// dup: a decoration held 25 times already, paid as quest points.
typedef struct social_chest_reward { int kind, amount, rarity, chest; bool dup, miss, sure; } social_chest_reward; // miss: the reel landed on nothing; sure: the guaranteed square (backend chest_extras.go)
// daily: the VIP daily reward chest (backend vip_daily.go), its level; squares: its squares (up to 5), 0 for the tier's.
typedef struct social_chest_open { int seq, kind, tier, count, item_count, daily, squares; social_chest_reward items[SOCIAL_CHEST_ITEMS]; } social_chest_open;
// Odds per mille (Common, Rare, Epic, Legendary); floor: the least rarity of a chest's last roll; coins: min/max points.
typedef struct social_chest_info { bool known; int rolls[4], odds[4][4], pack_odds[4][4], floor[4], hit[4], ultra[4], vip_ultra[4], vip_legendary[4], vip_mythic[4], coin_jackpot[4], jackpot_scales, coin_hit[4], coins[4][2], vip_points; } social_chest_info; // hit: per mille a square lands on an item; ultra: of those, per 10000 a snake tag slot (rarity 4); vip_ultra: the same for a VIP 3 Pass in VIP chests; vip_legendary: VIP chests' Legendary (VIP 2 Pass) per mille of the rarity roll, vip_mythic: their Mythic (SVIP Pass) per 100000 hits (both 0 on older backends); coin_jackpot: per 100000 hits, jackpot_scales in Scale chests; coin_hit: Scale chests' own hit per mille (0 on older backends: hit)
// Recent Winners (backend chest_extras.go): a Legendary or Ultra rare chest square; user 0 and no name: Anonymous.
#define SOCIAL_CHEST_WINNERS 30
typedef struct social_chest_winner { social_id user; char name[64]; int kind, tier, rarity, item, amount; time_t at; } social_chest_winner;
// The Choice crate's kind in reward codes (30000+kind*10+tier) and how many options a tier may show.
#define SOCIAL_CHEST_CHOICE (SOCIAL_CHEST_KINDS+1)
#define SOCIAL_CHOICE_OPTIONS 16
// Top Up (backend topup.go): Scales spent in the store today and this month unlock milestones. A milestone's chests
// (per tier, of chest_kind), Scales back, Common decorations and decoration packs. claimed: bits by index.
#define SOCIAL_TOP_UP_STEPS 24
#define SOCIAL_TOP_UP_LEADERS 20
typedef struct social_top_up_leader { social_id user; char name[64]; int spent; } social_top_up_leader;
typedef struct social_top_up_step { int need, chests[4], scales, decorations, packs; } social_top_up_step;
typedef struct social_top_up {
  bool known; int day_count, month_count; social_top_up_step day[SOCIAL_TOP_UP_STEPS], month[SOCIAL_TOP_UP_STEPS];
  int day_spent, month_spent, chest_kind; unsigned day_claimed, month_claimed; time_t day_end, month_end;
  bool choice; // claims give Choice crates (sent with code "choice"); older backends: chests of chest_kind
  social_chest_open claim; // the last claim: kind 0 daily / 1 monthly, tier its index; chests as kind 30000+kind*10+tier
  // Top Up leaderboard (backend topup_board.go, 2026-12-07): most spent today, this month, in total. user 0: Anonymous.
  bool board_known; int board_count[3]; social_top_up_leader board[3][SOCIAL_TOP_UP_LEADERS];
} social_top_up;
// The viewer's wallet (backend wallet.go): clan points (apart from quest points: for donating to a clan), VIP items in
// the inventory, timed VIP, the store's prices, and this week's received point gifts.
typedef struct social_sticker_pack { int level, price, count; bool owned; social_sticker stickers[4]; } social_sticker_pack;
// ladder: points per level from the server (2026-12-05; uncapped: no weekly cap); daily_*: the daily reward chest per level.
typedef struct social_vip_level { bool known, uncapped; int level, points, next, week, week_cap, bank, seen, passes[7], point_time, ladder[7];
  int daily_squares[7], daily_odds[7][4], daily_scales[7][2]; bool daily_ready; time_t week_end, day_end;
  // SVIP sticker packs (backend svip_stickers.go): the level each is for, its price in Scales, bought, its stickers.
  social_sticker_pack packs[4]; int pack_count;
  // VIP Store level sets (backend vip_sets.go), by level 1-7; set_known false on backends from before.
  bool set_known, set_owned[8]; int set_price[8];
  // Level passes sold in the VIP Store (2026-12-07), by level; only the own level's can be bought. 0: not sold.
  int pass_price[8];
  int pack_points[3]; // VIP points each VIP item donates (60, 200, 1500 from older backends)
} social_vip_level;
#define SOCIAL_MARKET_PAGE 20
#define SOCIAL_MARKET_CHEST 1000
enum {SOCIAL_MARKET_POST=1,SOCIAL_MARKET_BUY,SOCIAL_MARKET_COUNTER,SOCIAL_MARKET_REVIEW,
  SOCIAL_MARKET_BID,SOCIAL_MARKET_STAR,SOCIAL_MARKET_CANCEL,SOCIAL_MARKET_WITHDRAW,SOCIAL_MARKET_READ};
typedef struct social_market_asset {
  int kind;
  char amount[24],name[161];
} social_market_asset;
typedef struct social_market_listing {
  social_id id,seller;
  time_t start,end;
  bool starred,leading,has_bid;
  char owner[33],bid[24];
  social_market_asset give,want;
} social_market_listing;
typedef struct social_market_event {
  social_id id;
  time_t at;
  bool review,withdraw,fresh,sold,bought; // fresh: not read yet; sold/bought: the trade went through (seller/buyer)
  char status[96],reason[961],handle[33];
  social_market_asset give,want;
} social_market_event;
typedef struct social_market {
  bool ready,more;
  int tab,page,own,limit,unread,updates; // limit: active listings allowed (VIP level), 3 from older backends
  size_t listing_count,event_count;
  social_market_listing listings[SOCIAL_MARKET_PAGE];
  social_market_event events[SOCIAL_MARKET_PAGE];
} social_market;

typedef struct social_wallet {
  double clan_points, clan_points_earned; int vip[3], vip_cost[3]; time_t vip_until; bool vip_permanent;
  int received, receive_limit, sponsored_left, sponsored_vip_left;
  // Tags of the player's own (backend snake_tags.go): the slots they have, those bought, the most there can be,
  // a slot's price in quest points, and whether another can be bought.
  int tag_slots, tag_slots_bought, tag_slots_max, tag_slot_cost; bool tag_slots_buy;
  int tag_slot_items; // tag slots waiting in the inventory, to use or gift
  // Items that arrived in the inventory and are not seen yet (backend inventory_new.go): VIP 7 days, 30 days, permanent, tag slots.
  int new_items[4];
  // Chests (backend chests.go): held and the price of each kind and tier (0: not offered), the tables, the last opening.
  int chests[SOCIAL_CHEST_KINDS][4], chest_cost[SOCIAL_CHEST_KINDS][4];
  social_chest_info chest_info;
  social_chest_open chest_open;
  // Bought today per tier, the daily limits (0: none; all 0 on older backends), today's free Bronze draw, when the UTC day ends.
  int chest_bought[4], chest_limit[4], chest_reset_cost[4]; bool chest_free; time_t chest_day_end;
  // Per kind limits on top (0: none; Diamond Scale chests 9 a day) and what was bought of each today.
  int chest_kind_bought[SOCIAL_CHEST_KINDS][4], chest_kind_limit[SOCIAL_CHEST_KINDS][4];
  // Backend chest_extras.go (all 0 on older backends): openings since the last Legendary per kind and tier, every how
  // many openings a tier guarantees (0: never) and the rarity it guarantees per kind, Recent Winners, Choice crates.
  int chest_pity[SOCIAL_CHEST_KINDS][4], chest_guarantee_every[4], chest_guarantee_rarity[SOCIAL_CHEST_KINDS];
  social_chest_winner chest_winners[SOCIAL_CHEST_WINNERS]; int chest_winner_count;
  int choice_crates[4], choice_option_count[4]; social_chest_reward choice_options[4][SOCIAL_CHOICE_OPTIONS];
  social_top_up top_up;
  // VIP levels (backend vip_levels.go, VIP_LEVELS.md): level 0 none, 1 VIP ... 7 SVIP 3; total points, the next
  // level's total (0 at the top), this week's donations and the cap, banked pack points, the daily reward, the
  // level-up window already shown, level passes held (index level-1), VIP seconds a donated point adds now.
  social_vip_level vip_level;
} social_wallet;
// Chest openings shared in the chats, newest last, to watch again.
#define SOCIAL_CHEST_SHARES 24
typedef struct social_chest_share { social_id message_id; social_chest_open open; } social_chest_share;
// Daily, weekly and milestone quests (backend quests.go).
enum { SOCIAL_QUEST_WARMUP=1, SOCIAL_QUEST_GROWER, SOCIAL_QUEST_BIG_GROWER, SOCIAL_QUEST_HUNTER, SOCIAL_QUEST_DOUBLE, SOCIAL_QUEST_TIME, SOCIAL_QUEST_SURVIVOR, SOCIAL_QUEST_TOP, SOCIAL_QUEST_DOME_KILLS, SOCIAL_QUEST_DOME_SCORE, SOCIAL_QUEST_CLAN_RUN,
  // 2026-12-07: six dailies, these only in slots 3-5.
  SOCIAL_QUEST_OPEN_GAME, SOCIAL_QUEST_CHATTER, SOCIAL_QUEST_RAMPAGE, SOCIAL_QUEST_GIANT, SOCIAL_QUEST_PLAYER, SOCIAL_QUEST_KINDS };
#define SOCIAL_DAILY_QUESTS 6
#define SOCIAL_QUEST_CHESTS 8
enum { SOCIAL_WEEKLY_REGULAR, SOCIAL_WEEKLY_CENTURION, SOCIAL_WEEKLY_BIG_SNAKE, SOCIAL_WEEKLY_CONSISTENT, SOCIAL_WEEKLY_DOME,
  // Day runs (2026-11-22): signing in, the global or regional chat, a finished game, each on 7 days in a row.
  SOCIAL_WEEKLY_LOGIN_DAYS, SOCIAL_WEEKLY_CHAT_DAYS, SOCIAL_WEEKLY_PLAY_DAYS, SOCIAL_WEEKLY_KINDS };
enum { SOCIAL_MILESTONE_KILLS, SOCIAL_MILESTONE_PLAY, SOCIAL_MILESTONE_SCORE, SOCIAL_MILESTONE_TOP_DAYS, SOCIAL_MILESTONE_DOME, SOCIAL_MILESTONE_LOYAL, SOCIAL_MILESTONE_KINDS };
// day: daily points (week: weekly points of a weekly quest); claim: done and waiting for Claim; fixed: never swapped (Open the Game).
typedef struct social_quest { int kind, progress, target, day, week; double points; bool done, claim, claimed, fixed; } social_quest;
// A step of the daily points bar: Scales, or a decoration chest (tier 1-3) of kind (chest kinds 3-5).
typedef struct social_quest_chest { int points, scales, chest, kind; bool claimed; } social_quest_chest;
typedef struct social_milestone_quest { int kind, tier, tiers; long long value, targets[4]; int points[4]; } social_milestone_quest;
typedef struct social_quests {
  bool known, eligible, swapped, all_done; int streak; double all_bonus, streak_bonus; time_t day_ends, week_ends;
  social_quest daily[SOCIAL_DAILY_QUESTS]; size_t daily_count;
  int day_points, all_points; social_quest_chest chests[SOCIAL_QUEST_CHESTS]; size_t chest_count;
  // The weekly points bar (2026-12-08), drawn under the daily one; its steps are claimed with Value 100+step.
  int week_points; social_quest_chest week_chests[SOCIAL_QUEST_CHESTS]; size_t week_chest_count;
  double ach_scales, ach_tiers[4]; social_quest weekly[SOCIAL_WEEKLY_KINDS]; size_t weekly_count;
  social_milestone_quest milestones[SOCIAL_MILESTONE_KINDS]; size_t milestone_count;
} social_quests;
typedef struct social_block {social_id owner,target;} social_block;
typedef struct social_mute {social_id user,actor;int scope;time_t until;char reason[128];} social_mute;
// Staff requests and warnings (backend staff_asks.go). kind: SOCIAL_ASK_*; status 0 pending, 1 done, 2 declined, 3 replaced,
// 4 lapsed, 5 removed. fields: rename 1 name, 2 handle; tag/skin 1 tag, 2 skin. name/handle: suggestions (clan name and
// tag; update: the lowest client version). item: the tag, skin or warning.
#define SOCIAL_STAFF_ASKS 32
#define SOCIAL_SENT_ASKS 100
#define SOCIAL_WARNINGS 256
#define SOCIAL_WARNING_FLAGS 64
enum{SOCIAL_ASK_RENAME=1,SOCIAL_ASK_AVATAR=2,SOCIAL_ASK_BANNER=3,SOCIAL_ASK_TAG_SKIN=5,SOCIAL_ASK_CLAN_NAME=6,SOCIAL_ASK_CLAN_OWNER=7,SOCIAL_ASK_RULES=8,SOCIAL_ASK_WARNING=9,SOCIAL_ASK_UPDATE=10,SOCIAL_ASK_SURVEY=11};
typedef struct social_staff_ask {social_id id,user,team,actor,item;int kind,fields,status,option_count;bool forced;time_t created,expires,answered;char reason[256],name[64],handle[24],answer[128],options[6][84];} social_staff_ask;
typedef struct social_warning {social_id id,user,actor;time_t created,expires;char reason[256];} social_warning;
typedef struct social_warning_flag {social_id user;time_t created,deadline;int count,status;} social_warning_flag;
// summoned: the reported player staff called into this ticket (0 none). Until that player has answered in it
// (summon_answered), their client shows them nothing else of the social windows.
typedef struct social_report {social_id id,reporter,sender,message,target;social_channel channel;time_t created_at;char text[SOCIAL_TEXT],reason[128];bool closed,resolved;
  social_id summoned;time_t summon_at;bool summon_answered;
  // A partner's redemption ticket: the coins taken and the US cents to pay. Only the partner closes it.
  bool payout;int payout_coins,payout_cents;
  // The payout schedule (backend partner_payout.go): when a ticket over the 14-day limit is due (0 not scheduled), its
  // instant payment request (1 asked, 2 approved, 3 declined, with the reason), the level it was redeemed at, withheld.
  time_t payout_due;int payout_instant;char payout_instant_reason[128],payout_level[12];bool payout_withheld;
  // A score dispute's ticket (backend disputes.go): the flagged score's record; staff close it keeping the flag
  // (value 2) or approving the score (value 3). "" for any other ticket.
  char dispute[160];} social_report;
// accessory (-1 none), tag (0 none), ntl_tag (-1 none): the cosmetics submitted with the skin, as on social_skin.
typedef struct social_submission {social_id id,creator;char name[64],code[MAX_SKIN_CODE_LEN+1],reason[128];time_t created;int status;int accessory,ntl_tag;social_id tag;} social_submission;
// ended: the snake no longer plays; its card says who killed it (killed_user's killed_handle, else the reserved account
// killed_reserved (killed_reserved_id), else the snake name killed_name; all empty: no "Killed by" line).
// An observed card (user 0) whose snake name is an unclaimed account's: reserved, reserved_name; an account's that
// claimed it: owner_user, owner_handle.
typedef struct social_milestone {social_id id,user;int score,up,down,my_vote;char snake_name[64],server[32];time_t created;
  bool death_replay; // an observer's recording of the death is kept (backend death_replays.go)
  bool killed_anonymous;bool ended;social_id killed_user,killed_reserved_id;char killed_name[64],killed_handle[40],killed_reserved[32];
  social_id reserved,owner_user;char reserved_name[32],owner_handle[40];
  // The game's score is tagged [BOTTED] or [RIVALLESS]: its flags (the warning on the card opens them).
  bool flagged;score_flags flags;} social_milestone;
#define SOCIAL_STREAMS 64
// A live stream found on Twitch/YouTube or linked by a player (user != 0).
typedef struct social_stream { char platform[8], channel[48], title[96], url[128], channel_url[128]; int viewers, likes; social_id user, id; int up, down, vote; uint32_t thumbnail[4096]; bool has_thumbnail;
  social_id owner; char server[32]; // the verified player who linked this Twitch channel, and their server when they show it
} social_stream;
// A clan event: hosted on a game server for a while, with goals from a fixed
// list. status: 0 planned, 1 running, 2 completed, 3 failed, 4 cancelled.
// joined and present are sent to the clan's members only; count to everyone.
#define SOCIAL_EVENT_GOALS 6
#define SOCIAL_EVENT_PEOPLE 64
typedef struct social_event {
  social_id id,team,creator;long long start,duration;char server[32];
  // kind: 1 score, 2 clan domination (minutes), 3 clan war (kills, of enemy or of any clan when 0), 4 power in numbers (snakes).
  struct{int kind,target,progress;social_id enemy;bool done;} goals[SOCIAL_EVENT_GOALS];int goal_count;
  int status,count;bool is_public;
  // tier: how hard its goals are, 0 bronze .. 3 diamond. ended: when it was completed, failed or cancelled.
  int tier;long long ended;
  // repeat: the hours from one start to the next for a repeating event, 0 for one held once.
  int repeat;
  // For a member: the seconds they have been in it online, the seconds that surely earn its rewards, and whether it ended without them ever joining.
  long long attended,attendance_needed;bool missed;
  // For a participant: their time is not running (not playing on the event's server, and the break has run out).
  bool paused;
  // For a member: too little of the event is left (or was, when they first joined) for it to count for them.
  bool late;
  // Once completed, for the clan's members: what it paid each participant who earned it (in quest points),
  // how many they were, and whether this player was one of them.
  double reward;int rewarded_count;bool rewarded;
  social_id joined[SOCIAL_EVENT_PEOPLE],present[SOCIAL_EVENT_PEOPLE];int joined_count,present_count;
} social_event;
// Slim snapshots (backend snapshot_slim.go): only the players this one has to do with come with each
// snapshot. Any other player the interface looks up is noted here and asked for with the next snapshot
// (users=), kept while it is shown, and asked for again now and then so it stays current.
#define SOCIAL_WANTED 256
typedef struct social_wanted {
  social_id ids[SOCIAL_WANTED];uint64_t looked[SOCIAL_WANTED],asked[SOCIAL_WANTED];bool have[SOCIAL_WANTED];size_t count;
  struct social_profile* profiles; // SOCIAL_WANTED of them, once one has come
  bool fresh; // one not yet asked for: the next snapshot is fetched at once
} social_wanted;
// The sections fetched only while a page showing them is open (want=).
typedef enum { SOCIAL_WANT_SKINS, SOCIAL_WANT_RESERVED, SOCIAL_WANT_REPORTS, SOCIAL_WANT_SUBMISSIONS, SOCIAL_WANT_COUNT } social_want;
typedef struct{bool has;int version;char token[65];struct{char label[64],name[64],before[32],after[32];} rows[128],estimates[16];int row_count,estimate_count;} social_partner_contract_preview;

enum { SOCIAL_INTERACTION_REACTIONS = 128, SOCIAL_INTERACTION_DURATION_MS = 6000, SOCIAL_INTERACTION_COOLDOWN_MS = 10000 };
// kind SOCIAL_INTERACTION_STICKER: an SVIP sticker reaction, drawn from hash (backend interaction.go).
enum { SOCIAL_INTERACTION_STICKER = 33 };
typedef struct social_interaction_reaction {
  social_id snake;
  int kind;
  uint64_t expires;
  social_id sticker;
  char hash[17];
  bool animated;
} social_interaction_reaction;

typedef struct social_snapshot {
  bool interaction_ready;
  char interaction_server[32];
  social_id interaction_snake;
  int64_t interaction_session;
  social_interaction_reaction interactions[SOCIAL_INTERACTION_REACTIONS];
  size_t interaction_count;
 const social_profile* directory_users;size_t directory_user_count;
 social_wanted* wanted; // the service's, for social_get_profile
 size_t skin_total; // the repository's size, sent while its skins are left out
 int upload_limits[5];
  bool partner_spectator; // Only set on the separate read-only partner dashboard.
  bool screenshot_preview; // Only the isolated local screenshot server sets this.
 char discord_invite[128];
 char clan_tag_symbols[17]; // the symbols a clan tag may have besides letters and digits ("!~" before the server told)
 social_event events[128];size_t event_count;
 // The snakes on this game server that carry a tag right now, marked by the player, a clanmate or a party member:
 // kind 4 is [FAKE] (Fake Detected), 5 is [TARGET] (Attack).
 // For a target: where someone who hears the mark last saw it (seen), a few seconds ago at most.
 struct{social_id snake;int kind;bool seen;float x,y;double seen_at;} fakes[64];size_t fake_count;
 // Referrals: the player's own code ("" until they make one), the invited members that count, and the points earned in all and still to spend.
 // self_quests: the quests whose points were claimed, one bit each.
 // Points come in halves (a bronze clan event is worth half of one).
 char self_referral[16];int self_invites,self_quests;double self_points_earned,self_points;
 // The Partner Program (the backend's partner.go): whether the viewer is an official partner, their code, their
 // coins, how often they redeemed each offer of the shop, the accounts made with their code, and the currency
 // to show prices in (rate: how many of it a US dollar is worth; 0 none known). partners: who is one, for admins.
 bool self_partner;char self_partner_code[16];char self_partner_link[32]; /* the name of the partner's referral link, slither-social.com/join/<name> */time_t self_partner_entry_until; /* while a partner code may still be entered in Settings */social_id self_referred_by_partner;
 /* The rates that apply to the viewer (backend partner_terms.go): their binding contract when locked, else today's.
    offer_count 0: an older backend sent none, social_partner_offers and the fixed rates apply. */
 struct{bool locked;int version,coins_per_invite,discord_bonus_halves,discord_group_size,discord_group_coins,offer_count;time_t accepted_at;struct{int coins,cents,limit;} offers[SOCIAL_PARTNER_OFFERS];
   /* version 2: levels (name, invites to reach, US cents per 100 coins, one-time bonus), smallest cash redemption, non-cash items, streaming */
   int level_count;struct{char name[12];int invites,cents100,bonus;double stream_coins_per_hour;} levels[4];int min_redeem,item_count;struct{char kind[8];int coins,amount;} items[4];int stream_coins_per_hour,stream_hours_per_day,stream_min_viewers;} partner_terms;
 /* A server-generated offer; only the token/version of the displayed preview may be accepted. */
 social_partner_contract_preview partner_refresh;
 /* The partner's level and figures (backend partner_levels.go); has false without a version 2 contract. */
 struct{bool has;char level[12],next_level[12];int level_index,cents100,next_invites,verified,pending,worth_cents,window_paid,window_limit,stream_today,stream_cap;time_t window_reset;double from_invites,from_discord,from_streaming,from_levels,from_gifted,spent;} partner_stats;
 /* The streaming checklist (backend partner_stream.go). */
 struct{bool has,linked,live,title,link,viewers_ok,in_game,bot_off,focused,active,real_input,earning,capped;double viewers;int today,cap;} partner_stream;bool self_partner_banned;
 /* Admins: every partner invite with its review status ("verified", "suspicious", "verifying", "voided") (backend partner_review.go). */
 struct{social_id partner,user;time_t created;char status[12];int score,reasons;bool cleared;} partner_reviews[256];size_t partner_review_count;time_t self_partner_retry_at; /* a denied request: when the viewer may ask again */double self_partner_coins,self_partner_coins_earned;int self_partner_redeemed[SOCIAL_PARTNER_OFFERS];
 struct{social_id user;time_t created_at;bool verified,flagged,denied,claimed,discord_ready,discord_claimed;double claimable;social_id weekly_play_week;int weekly_play_seconds,weekly_play_target;bool weekly_play_claimed;} partner_invites[SOCIAL_USERS];size_t partner_invite_count;
 char partner_discord_url[128];struct{char user[24],name[96],display_name[96],avatar[256];time_t joined;int messages;bool present,qualified,claimed,rejoined;social_id ghost; /* their Discord dummy (backend chat_bridge_inbound.go), 0 from older servers */} partner_discord_invites[SOCIAL_USERS];size_t partner_discord_invite_count;
 struct{char code[4];double rate;time_t at;} partner_currency;
 social_id partners[SOCIAL_USERS];size_t partner_count;
 // For community staff: who invited whom.
 struct{social_id user,by;} referrals[SOCIAL_USERS];size_t referral_count;
 social_stream streams[SOCIAL_STREAMS];size_t stream_count;char self_stream[128];
 // Twitch channel linking: offered by the server, the caller's linked channel, and the one-time code of an unfinished sign-in.
 bool twitch_linking,self_twitch_server,self_twitch_hidden;char self_twitch[48],self_twitch_state[72];
 // YouTube channel linking shares the sign-in code and both stream options with Twitch.
 bool youtube_linking;char self_youtube[48];
 // Temporary: the caller is a community admin with testing mode on, which lifts waits and count limits.
 bool self_testing;
 // How many messages of one chat the server lets this account read back (2048 VIP, 1024 verified, 256 unverified); 0 from an older server.
 int chat_history;
 social_achievement_definition achievement_catalog[64];size_t achievement_catalog_count;
 social_achievement achievements[2560];size_t achievement_count;
 social_achievement achievement_activity[128];size_t achievement_activity_count;
 social_play_request play_requests[128];size_t play_request_count;
 social_party parties[32];size_t party_count;
 social_party_invite party_invites[SOCIAL_PARTY_INVITES];size_t party_invite_count;
 social_play_cooldown play_cooldowns[16];size_t play_cooldown_count;
  char self_email[255];bool email_enabled,expiry_enabled;bool self_password; // the account signs in with a password
  // The account's accepted extra snake names (backend identifiers.go).
  char self_identifiers[3][32];int self_identifier_count;
  // Bit k: self_identifiers[k] is Match Entirety (A2). Names a claim brought that are kept for good (A3).
  unsigned self_identifier_exact;char self_locked[8][32];int self_locked_count;
  // Observed games credited while away (backend away_credit.go): the Welcome back popup, games 0 = none.
  int away_games,away_best;long long away_total;
  // Its newest games (the popup's dropdown), newest first.
  struct {time_t at;int score;char ip[64];char nick[40];} away_list[50];int away_list_count;
  char system_update_id[64],system_update_message[801];time_t system_update_until;
  bool available; char status[256]; social_id self_id; uint64_t revision;
  bool beta_tester;social_id beta_testers[SOCIAL_DIRECTORY_USERS];size_t beta_tester_count;
  social_profile users[SOCIAL_USERS]; size_t user_count;
  social_team teams[SOCIAL_TEAMS]; size_t team_count;
  social_clan_marker clan_markers[SOCIAL_MEMBERSHIPS]; size_t clan_marker_count;
  // The clan emojis written in the messages sent that the player may see (the snapshot's emojis).
  social_clan_emoji emoji_refs[SOCIAL_EMOJI_REFS]; size_t emoji_ref_count;
  // What a censored letter is drawn as (backend chat_censor.go), "" before the server said: "*".
  char censor_char[8];
  // The player's stickers and the ones in the messages sent, and how many the player's list holds.
  social_sticker stickers[SOCIAL_STICKERS]; size_t sticker_count; int sticker_limit;
  social_membership memberships[SOCIAL_MEMBERSHIPS]; size_t membership_count;
  social_friendship friends[SOCIAL_REQUESTS]; size_t friend_count;
  social_request requests[SOCIAL_REQUESTS]; size_t request_count;
  social_message messages[SOCIAL_MESSAGES]; size_t message_count;
  social_chest_share chest_shares[SOCIAL_CHEST_SHARES]; size_t chest_share_count;
  social_notification notices[SOCIAL_NOTIFICATIONS]; size_t notice_count;
  social_skin skins[SOCIAL_SKINS]; size_t skin_count;
  social_snake_tag tags[SOCIAL_TAGS]; size_t tag_count;
  social_tag_invite tag_invites[SOCIAL_TAG_INVITES]; size_t tag_invite_count;
  social_gift gifts[SOCIAL_GIFTS]; size_t gift_count;
  social_wallet wallet;
  social_market market;
  social_decoration decorations[SOCIAL_DECORATIONS]; size_t decoration_count;
  int equipped_decorations[4];
  social_decoration_pack decoration_packs[SOCIAL_DECORATION_PACKS]; size_t decoration_pack_count;
  int decoration_revision; // GET /v1/decorations is asked again when it changes (decoration_fx.inc)
  social_quests quests;
  social_announcement announcements[SOCIAL_ANNOUNCEMENTS]; size_t announcement_count;
  // The mail of the player's clans (backend rewards.go): ranking rewards and completed events' stash points.
  social_clan_mail clan_mails[SOCIAL_CLAN_MAILS]; size_t clan_mail_count;
  // The Notice Board, and the newest notice the player has seen.
  social_board_notice board_notices[SOCIAL_BOARD_NOTICES]; size_t board_notice_count; social_id notice_board_seen;
  // Rankers: snakes in a top ten of the viewer's region with a ranking score, played without the client
  // (so nobody's account), highest first.
  struct{char name[64],server[32],clan[16];int score;} rankers[SOCIAL_RANKERS]; size_t ranker_count;
  struct{char key[16],name[64],tag[15];} ranker_clans[512];size_t ranker_clan_count;
  // For developers only: the observers' snakes (the server's own headless players), each with the game server it
  // plays on, its place and score; highest score first.
  struct{char name[64],server[32];int rank,score,slot,ping;bool ai,test,ai_v2,squad;float x,y;} observers[SOCIAL_OBSERVERS]; size_t observer_count; /* test: a developer's test bot (Test Crew) */
  social_reserved reserved[SOCIAL_RESERVED]; size_t reserved_count;
  // The snakes on the viewer's game server that wear a tag, their own included.
  struct{social_id snake,tag;} worn_tags[SOCIAL_WORN_TAGS]; size_t worn_tag_count;
  social_block blocks[SOCIAL_BLOCKS];size_t block_count;
  social_mute mutes[SOCIAL_MUTES];size_t mute_count;
  // Staff requests: the viewer's pending ones, active warnings and the ban limit; for staff the recent requests, every
  // active warning and the warning-limit flags.
  social_staff_ask staff_asks[SOCIAL_STAFF_ASKS];size_t staff_ask_count;
  social_warning warnings[64];size_t warning_count;int warning_limit;
  social_staff_ask sent_asks[SOCIAL_SENT_ASKS];size_t sent_ask_count;
  social_warning all_warnings[SOCIAL_WARNINGS];size_t all_warning_count;
  social_warning_flag warning_flags[SOCIAL_WARNING_FLAGS];size_t warning_flag_count;
  social_report reports[SOCIAL_REPORTS];size_t report_count;
  social_submission submissions[SOCIAL_SKINS];size_t submission_count;
  social_milestone milestones[128];size_t milestone_count;
  char policy_version[64],policy_text[6000];int staff_online;bool registration_open;
  // The Vlither Social account pinned in Private Chat while it answers there (backend vlither_chat_ai.go); 0 off.
  social_id chat_assistant;
} social_snapshot;
typedef enum social_action {
  SOCIAL_SEND_FRIEND_REQUEST, SOCIAL_ACCEPT_REQUEST, SOCIAL_REJECT_REQUEST,
  SOCIAL_REMOVE_FRIEND, SOCIAL_SEND_MESSAGE, SOCIAL_CREATE_TEAM, SOCIAL_JOIN_TEAM,
  SOCIAL_INVITE_USER, SOCIAL_REMOVE_MEMBER, SOCIAL_SUSPEND_MEMBER, SOCIAL_PROMOTE_ADMIN,
  SOCIAL_DEMOTE_ADMIN, SOCIAL_MARK_READ, SOCIAL_SUBMIT_SKIN, SOCIAL_VOTE_SKIN,
  SOCIAL_UPDATE_PRESENCE, SOCIAL_SET_INVITE_POLICY, SOCIAL_SET_PRIVACY,
  SOCIAL_MARK_CHAT_READ, SOCIAL_SET_ACTIVE_TEAM,
  SOCIAL_SET_PROFILE, SOCIAL_BLOCK_USER, SOCIAL_UNBLOCK_USER, SOCIAL_REPORT_MESSAGE,
  SOCIAL_MUTE_USER, SOCIAL_RESOLVE_REPORT, SOCIAL_SET_COMMUNITY_ROLE, SOCIAL_SET_TEAM_IMAGE,
  SOCIAL_BAN_USER,SOCIAL_ACCEPT_POLICY,SOCIAL_SET_AVATAR,SOCIAL_REVIEW_SKIN,SOCIAL_DELETE_SKIN,SOCIAL_VOTE_MILESTONE,SOCIAL_SEND_STAFF_MESSAGE,SOCIAL_SEARCH_USERS,SOCIAL_DEBUG_ADMIN,SOCIAL_SET_CLAN_PRIVACY,SOCIAL_SEND_TICKET_MESSAGE,SOCIAL_CONTACT_STAFF,SOCIAL_LEAVE_TEAM,SOCIAL_TRANSFER_CLAN,SOCIAL_DISSOLVE_CLAN,SOCIAL_SET_CLAN_IDENTITY,SOCIAL_ACK_DELIVERY,SOCIAL_REDEEM_ADMIN_CODE,
  SOCIAL_REQUEST_EMAIL_CODE,SOCIAL_VERIFY_EMAIL,SOCIAL_REQUEST_DELETE_CODE,SOCIAL_DELETE_ACCOUNT,SOCIAL_REVIEW_CLAN,SOCIAL_REQUEST_PLAY,SOCIAL_RESPOND_PLAY,SOCIAL_CANCEL_PLAY,SOCIAL_CREATE_ACCOUNT,SOCIAL_SET_TEAM_COLOR,SOCIAL_DELETE_MESSAGE,SOCIAL_SAVE_CLAN_SETTINGS,SOCIAL_LEAVE_PARTY,SOCIAL_DISBAND_PARTY,SOCIAL_VOTE_ACHIEVEMENT,SOCIAL_SHARE_ACHIEVEMENT,SOCIAL_SET_ACHIEVEMENT_ACCESS,SOCIAL_FINISH_GAME,SOCIAL_LINK_STREAM,SOCIAL_VOTE_STREAM,SOCIAL_SET_STREAM_ACCESS,SOCIAL_REPORT_STREAM,SOCIAL_DELETE_STREAM,SOCIAL_LINK_TWITCH,
  SOCIAL_SET_CLAN_SKIN, // team_id and code; an empty code removes the skin
  SOCIAL_SET_TESTING_MODE, // value 1 or 0; community admins only
  SOCIAL_RESIGN_ADMIN, // the caller gives up their own community role; value 1: only the developer role (stays an admin)
  SOCIAL_SET_VIP, // user_id and value 1 or 0; community admins only
  SOCIAL_CREATE_EVENT, // team_id, item_id (start time, 0 for now), duration_seconds, value (hours until it is held again, 0 for once), text (server), code (goal kinds, comma separated)
  // SOCIAL_UPDATE_PRESENCE: presence, code (the Attack targets in sight, as "snake:x:y" joined by commas)
  SOCIAL_CANCEL_EVENT, SOCIAL_JOIN_EVENT, SOCIAL_LEAVE_EVENT, // item_id: the event
  SOCIAL_MAKE_REFERRAL, // makes the caller's referral code, once
  SOCIAL_CLAIM_REWARD, // value: 2, 3, 4 buy VIP for 7 days, 30 days, for good (into the inventory); 101 to 104 the points of a completed quest
  SOCIAL_DONATE_POINTS, // team_id, value: how many halves of a clan point go from the caller to the clan's stash
  SOCIAL_BUY_CLAN_SLOTS, // team_id: a pack of member slots, paid from the clan's stash; owner and admins only
  SOCIAL_SUMMON_TICKET, // item_id: the ticket; value 1 summons its reported player into it, 0 dismisses them. Staff only
  SOCIAL_SET_REGION, // value: the caller's region, SOCIAL_REGION_*
  SOCIAL_SET_DM_PERMISSIONS, // value: who may write to the caller privately, SOCIAL_DM_*
  SOCIAL_SET_USER_HANDLE, // user_id, code: the new handle. Admins only: a player cannot change their own once it is set
  SOCIAL_REQUEST_DEV_FEATURE, // value: the developer feature (SOCIAL_DEV_FEATURE_*) the caller asks the community developers for
  SOCIAL_UPLOAD_TAG, // text: the name, asset: the picture file in base64, value: SOCIAL_TAG_* bits. Replaces the caller's own tag
  SOCIAL_SET_TAG_ACCESS, // item_id: the caller's tag, value: SOCIAL_TAG_* bits
  SOCIAL_DELETE_TAG, // item_id: the tag; its author, or a community admin
  SOCIAL_ADD_TAG, SOCIAL_REMOVE_TAG, // item_id: the tag, into or out of the caller's list
  SOCIAL_WEAR_TAG, // item_id: the tag to wear, 0 for none
  SOCIAL_SHARE_TAG, // item_id: the caller's tag; channel, user_id, team_id as for a message; value: how many players may redeem the invitation
  SOCIAL_REDEEM_TAG, // item_id: the invitation
  SOCIAL_VOTE_TAG, // item_id: the tag, value: 1 like, -1 dislike, 0 neither
  SOCIAL_REVIEW_TAG, // item_id: the upload, value: 1 approve, 0 deny (text: the reason). Community admins only
  SOCIAL_SET_TAG_LOOK, // item_id: the caller's tag, code: "rotation,scale,distance"
  SOCIAL_SEND_ANNOUNCEMENT, // text: the text, code: "audience;color;score;kills;minutes;vip;points;stash;achievement;handles;header". Community admins only
  SOCIAL_CLAIM_ANNOUNCEMENT, // item_id: the announcement whose rewards the caller takes
  SOCIAL_DISMISS_ANNOUNCEMENT, // item_id: the announcement the caller puts away
  SOCIAL_DELETE_ANNOUNCEMENT, // item_id: the announcement a community admin takes back
  SOCIAL_REQUEST_HANDLE, // code: the handle the caller asks the community admins for. They answer with SOCIAL_ACCEPT_REQUEST, or SOCIAL_REJECT_REQUEST and text: the reason
  SOCIAL_SET_AVATAR_GIF, // text: the address of the GIF a VIP member takes as their animated profile picture, "" for none
  SOCIAL_SAVE_RESERVED, // item_id: the reserved account to change, 0 for a new one; text: its name; code: its snake names, one a line; value: 1 automatic clan tag, 2 Static Name. Community admins only
  SOCIAL_DELETE_RESERVED, // item_id: the reserved account. Community admins only
  SOCIAL_CLAIM_RESERVED, // item_id: the reserved account the caller says is theirs ("Is this you?"); the community admins decide
  SOCIAL_PARTNER_REQUEST_SEND, // text: why the caller wants to become a partner; the community admins decide
  SOCIAL_PARTNER_MAKE_CODE, // a partner makes their partner code
  SOCIAL_PARTNER_REDEEM, // value: the offer (social_partner_offers); opens a redemption ticket
  SOCIAL_PARTNER_CONFIRM_PAID, // item_id: the caller's redemption ticket, whose money arrived; closes it
  SOCIAL_SET_PARTNER, // user_id, value 1 or 0: make a player a partner or end it. Community admins only
  SOCIAL_REPORT_KILL, // text: the snake name of a snake the player's snake just killed, value: its score; for "Killed by" on ranking cards
  SOCIAL_SAVE_SCORE_ENTRY, SOCIAL_DELETE_SCORE_ENTRY, // the developers' corrections of Top Scores entries (website only)
  SOCIAL_REQUEST_IDENTIFIER, // code: an extra snake name the caller also plays under; the community admins decide (SOCIAL_ACCEPT_REQUEST / SOCIAL_REJECT_REQUEST)
  SOCIAL_REMOVE_IDENTIFIER, // code: an extra snake name to give up, or whose request to take back
  SOCIAL_SAVE_CLAIMABLE_CLAN, // item_id: the claimable clan to change, 0 for a new one; text: its name; code: its tag. Community admins only
  SOCIAL_DELETE_CLAIMABLE_CLAN, // item_id: the claimable clan. Community admins only
  SOCIAL_CLAIM_CLAN, // team_id: the caller's clan (owner or admin), item_id: the claimable clan whose Top Clans games it asks for
  SOCIAL_SET_CLAN_TAGS, // team_id: a clan; code: up to 2 more tags it is tracked by on Top Clans, one a line. Community admins only
  SOCIAL_DELETE_BOARD, // value: 1 Top Scores, 2 Top Clans, 3 the ranking cards (milestones); empties that board for good. Developers only
  SOCIAL_UNBOT_SCORE_ENTRY, // text: a Top Scores entry's key; takes its [BOTTED] tag off. Developers only
  SOCIAL_SET_PUBLIC_ACCESS, // value 1: the website shows only "Under Construction" to all but the developers; 0 opens it again (website only)
  SOCIAL_REMOVE_CLAN_PLAYER, // text: a clan's board key, code: a tracked player; their games for it are dropped. Developers only (website)
  SOCIAL_SET_PROFILE_BANNER, // value 1: asset a PNG banner, or a GIF with code "zoom,cx,cy"; 2: asset "#rrggbb", code "1"/"0" (shown instead of the picture); 3: remove. VIP only
  SOCIAL_SET_PROFILE_ACCENT, // code: "#rrggbb x y;#rrggbb x y", "" to take it away. Verified accounts only
  SOCIAL_APPROVE_SCORE, // text: a flagged Top Scores record (ScoreRecord.ref); takes its [BOTTED] and [RIVALLESS] tags off, so it counts for its clan again. Developers only
  SOCIAL_DEV_CONFIG=128, // Decoration Studio commands use values 90 through 93.
  SOCIAL_BAN_RESERVED=130, // item_id: an unclaimed account; value 1 bans it from activities (off the boards, counts for no clan), 0 lifts that. Community admins only
  SOCIAL_CLAIM_CLAN_MAIL=132, // item_id: a clan mail; its stash points go to the clan. The clan's owner and admins, once
  SOCIAL_REVEAL_INSIGHTS, // team_id: a clan, value 1: everybody sees its Insights, 0: its members only. Owner and admins
  SOCIAL_SHARE_CLIP, // code: a Clip Repository clip's key; channel, user_id, team_id as for a message
  SOCIAL_SET_CLAN_REGION, // team_id: a clan from before regions, value: its region (SOCIAL_REGION_*), chosen once. Owner only
  SOCIAL_NOTICE_BOARD_SAVE, SOCIAL_NOTICE_BOARD_DELETE, // the website's admins only (never sent by the game)
  SOCIAL_NOTICE_BOARD_SEEN, // item_id: the newest Notice Board notice the player has now seen
  SOCIAL_SET_CLAN_MARKER=140, // team_id, value: color/emoji/image; duration_seconds: RGB; text: emoji; asset: image
  SOCIAL_PEPE_RUN_RESULT, // value: a Pepe Run score, duration_seconds: the seconds played since the last one (141)
  SOCIAL_RENAME_DISPLAY_NAME=154,
  SOCIAL_BETA_ACCESS=156,
  SOCIAL_BUY_DECORATION=240,
  SOCIAL_EQUIP_DECORATION=241,
  SOCIAL_UPLOAD_DECORATION_ART=242,
  SOCIAL_USE_ITEM=160, // value: the VIP item to use (SOCIAL_ITEM_VIP7 to SOCIAL_ITEM_VIP_PERMANENT)
  SOCIAL_SEND_GIFT, // item_id: SOCIAL_ITEM_*; value: VIP items or points in all; code: "claims" or "claims;1" (sponsored, admins); duration_seconds: until it expires; text: the note; channel, user_id, team_id as for a message
  SOCIAL_CLAIM_GIFT, // item_id: the gift
  SOCIAL_SWAP_QUEST, // value: the place (0 to 2) of a daily quest to swap for another, once a day
  SOCIAL_BUY_TAG_SLOT=170, // one more slot for a tag of the player's own, for quest points
  SOCIAL_SET_LINK_PERMISSION=171, // user_id, value: 1 takes link permission away (links show as plain text), 0 gives it back. Moderators
  SOCIAL_REPORT_LINK=172, // user_id: who posted it; text: the address; item_id: its chat message (0 elsewhere); value: 0 chat, 1 Notice Board, 2 clan mail, 3 ticket
  SOCIAL_STAFF_ASK=173, // staff: user_id (clan kinds: team_id), value: SOCIAL_ASK_*, text: reason, channel 1: forced, duration_seconds: until it lapses (warning: until it expires), item_id/code: per kind
  SOCIAL_STAFF_ASK_ANSWER=174, // item_id: the request, value 1 apply / 2 decline; text, code, user_id, channel: the answer
  SOCIAL_WARNING=175, // staff: value 1 issue (user_id, text, duration_seconds), 2 change expiry (item_id, duration_seconds from now, 0 never), 3 remove (item_id)
  SOCIAL_WARNING_FLAG=176, // staff: user_id, value 1 dismiss, 2 ban now (7 days), 3 24 more hours
  SOCIAL_REACT=177, // item_id: the message, text: the emoji, value 1 adds it, 0 takes the player's own off (backend reactions.go)
  SOCIAL_CLEAR_REACTIONS=178, // staff: item_id: the message, whose reactions all go
  SOCIAL_CLAN_EMOJI=179, // team_id; value SOCIAL_EMOJI_*; item_id: the emoji; text: its name; asset: the picture (add). Staff delete any clan's
  SOCIAL_BUY_EMOJI_SLOT=180, // team_id: one more clan emoji slot, for the stash
  SOCIAL_STICKER=181, // value SOCIAL_STICKER_*; item_id: the sticker; asset: the picture, text: its name, channel 1: Public (make)
  SOCIAL_SEND_STICKER=182, // item_id: the sticker; channel, team_id/user_id: the chat; reply_id
  SOCIAL_SKIN_USE=190, // a repository skin used: value 1 Load In Editor, 2 Copy Code (item_id: the skin), 3 played (code: the skin code)
  SOCIAL_INVENTORY_SEEN=191, // the new inventory items seen: value 0 every kind, otherwise that item kind (backend inventory_new.go)
  // Parties (backend party_invites.go). Create and settings: value the max joiners (0: as many as the tier allows),
  // channel SOCIAL_PARTY_FLAG_* bits.
  SOCIAL_PARTY_CREATE=192,SOCIAL_PARTY_SETTINGS=193,
  SOCIAL_PARTY_INVITE=194, // user_id: whom to invite
  SOCIAL_PARTY_ANSWER=195, // item_id: the invitation, value 1 join, 0 reject
  SOCIAL_PARTY_CANCEL_INVITE=196, // item_id: the invitation (its inviter or the host)
  SOCIAL_PARTY_LEAVE=197, // a host passes the party on unless it ends when its host leaves
  SOCIAL_PARTY_KICK=198, // user_id: the member the host removes
  SOCIAL_EDIT_MESSAGE=205, // item_id: the player's own text message, less than an hour old; text: its new text (backend message_edit.go)
  SOCIAL_SHARE_PARTY=207, // channel 0 / 5 / 2 (user_id): shares the player's party as a card (backend party_cards.go)
  SOCIAL_JOIN_PARTY_CARD=208, // item_id: the party of a shared card
  SOCIAL_PARTY_RADAR=209, // the host: value 1/0; text "platform:channel"; code "x,y" (0..1), empty while searching
  SOCIAL_SHARE_CONFIG=210, // VIP: asset the preset (JSON), text its name, code its hash; channel and target as a message (backend config_cards.go)
  SOCIAL_ASSIGN_CLAIMABLE_CLAN=217, // developers: item_id a claimable clan, team_id the Vlither-Social clan it becomes part of, value 1 its icon and banner too (backend clan_twins.go)
  SOCIAL_SHARE_SKIN=211, // asset the skin code, text its name; channel and target as a message (backend skin_cards.go)
  SOCIAL_CONFIG_REPO_VOTE=212, SOCIAL_CONFIG_REPO_USE=213, SOCIAL_CONFIG_REPO_DELETE=214, SOCIAL_CONFIG_REPO_REPORT=215, SOCIAL_CONFIG_REPO_PRIVACY=216 /* value 1 private, 0 public */, // item_id the config; vote value 1/-1/0, report text (backend config_repo.go)
  SOCIAL_SEND_VOICE=206, // verified players: asset a recording (any format, 3 MB at most) in base64; channel, team_id/user_id: the chat; reply_id (backend chat_voice.go)
  SOCIAL_SEND_IMAGE=204, // VIP: asset a picture file of up to 3 MB in base64; channel, team_id/user_id: the chat; reply_id (backend chat_images.go)
  SOCIAL_PARTNER_REFRESH=203, // value: offered version, text: comparison token; explicit acceptance only
  SOCIAL_PARTNER_INSTANT=201, // item_id: the caller's scheduled redemption ticket; asks the developers for instant payment
  SOCIAL_PARTNER_REVIEW=202, // admins: user_id the invite, value 1 clear / 2 void; or user_id the partner, value 3 and text the reason to end it
  SOCIAL_PARTNER_ENTER=200, // text: a partner's code or link name, entered by an account in its first week that has none
  SOCIAL_PARTNER_LINK=199, // text: the name of the partner's referral link (3 to 24 of a-z 0-9 - _), "" for the code-shaped one
  SOCIAL_PARTNER_CLAIM=151,SOCIAL_PARTNER_DISCORD_CLAIM=152,SOCIAL_PARTNER_DISCORD_LINK=153,
  SOCIAL_OPEN_DISPUTE=150, // text: a flagged score's record; opens that score's one dispute ticket (public to read)
  SOCIAL_REQUEST_CLAN_TAGS=155,
  SOCIAL_MUSIC_CHAT=227, // team_id: current room; value 9 for an image, 10 for a voice message
  SOCIAL_UNDO_ANNOUNCEMENT=228, // item_id: staff notification to withdraw and reverse
  SOCIAL_CLAN_DISCORD_BRIDGE=243, // team_id; value 1 pause, 2 resume, 3 unlink, 4 accept, 5 deny the clan's Discord bridge (owner and admins; backend discord_clan_bridge.go)
  SOCIAL_BUY_CLAN_DECORATION=244, // team_id, item_id: the decoration, value: its price; paid from the stash (owner and admins; backend clan_decorations.go)
  SOCIAL_BUY_CHEST=246, // item_id: chest kind, value: tier (1-4), duration_seconds: how many (1-10), team_id: unit price seen (backend chests.go)
  SOCIAL_OPEN_CHEST=247, // item_id: chest kind, value: tier, duration_seconds: how many (1-50)
  SOCIAL_SHARE_CHEST=248, // item_id: chest kind, value: tier, duration_seconds: how many to show; channel and target as a message; code "opened": the last opening
  SOCIAL_FREE_CHEST=249, // item_id: chest kind (Avatar, Card or Profile); today's free Bronze chest, opened at once
  SOCIAL_MUSIC_INVITE=262, // value 1: invite user_id; 2: share the room in channel 0 / 5 / 2 (user_id); 3: dismiss invitation item_id (backend music_invites.go)
  SOCIAL_CHOOSE_CHEST=261, // item_id: Choice crate tier, value: the picked option's kind, team_id: its amount, duration_seconds: how many crates (1-50) (backend chest_extras.go)
  SOCIAL_RESET_CHEST_LIMIT=257, // item_id: chest kind, value: tier, team_id: price seen, duration_seconds: UTC day end seen
  SOCIAL_VIP_DONATE=252, // value: Scales to donate as VIP points (backend vip_levels.go)
  SOCIAL_VIP_DAILY=253, // claims today's daily VIP reward
  SOCIAL_VIP_SEEN=254, // value: the level whose level-up window was shown
  SOCIAL_DECORATION_CREATOR=256, // value 1 save a decoration, 2 a pack (text: JSON), 3 delete a pack, 4 a decoration (item_id); SVIP 3 (backend creator_decorations.go)
  SOCIAL_VIP_NAME_COLOR=255, // code: "#rrggbb", or "" for the level's own colour (SVIP and up)
  SOCIAL_AWAY_SEEN=260, // the Welcome back popup was closed: its tally starts over (backend away_credit.go)
  SOCIAL_VIP_SET=259, // value: level; buys that level's card, font and profile in the VIP Store (backend vip_sets.go)
  SOCIAL_VIP_PASS=269, // value: the buyer's own level; buys that level's pass in the VIP Store
  SOCIAL_CLAN_ACHIEVEMENT=263, // team_id; value 1 save item_id (0 new, text name, code "metric;b;s;g;d"), 2 delete, 3 buy a slot, 4 members only (item_id 1) (backend clan_achievements.go)
  SOCIAL_PUBLIC_CARDS=271, // team_id, value 1: everybody may open the clan's Clan Member Cards, 0: its members only. Owner and admins (backend member_achievements.go)
  SOCIAL_CLAIM_QUEST=266, // value: daily quest slot (0-5); claims its Scales and daily points (backend quests.go)
  SOCIAL_QUEST_CHEST=267, // value: step of the daily points bar
  SOCIAL_CLAIM_ACHIEVEMENT_SCALES=268, // claims the Scales waiting for unlocked achievements
  SOCIAL_TOP_UP_CLAIM=251, // item_id: 0 daily, 1 monthly; value: clicked milestone index; claims that bar (backend topup.go)
  SOCIAL_MARKET=258, // channel: Market operation (backend market.go)
  SOCIAL_RECYCLE=250, // text: "kind:id:count" joined by commas (d decoration, v VIP item, s tag slots, c chest kind*10+tier) (backend recycle.go)
  SOCIAL_EQUIP_CLAN_DECORATION=245, // team_id, item_id: the decoration the clan wears, or 0 with value its kind (1-4) to take it off
  // Signed-out requests with their own endpoints; never sent as command numbers.
  SOCIAL_REQUEST_LOGIN_CODE=1000,SOCIAL_LOGIN,
  SOCIAL_LOGIN_PASSWORD, // text: the handle, secret: the password
  SOCIAL_SET_PASSWORD // secret: the new password, code: the current one ("" when the account has none yet)
} social_action;
// The numbers are the server's.
_Static_assert(SOCIAL_SUMMON_TICKET==82&&SOCIAL_SET_REGION==83&&SOCIAL_SET_DM_PERMISSIONS==84&&SOCIAL_SET_USER_HANDLE==85&&SOCIAL_REQUEST_DEV_FEATURE==86&&SOCIAL_UPLOAD_TAG==87&&SOCIAL_REDEEM_TAG==94&&SOCIAL_SET_TAG_LOOK==97&&SOCIAL_SEND_ANNOUNCEMENT==98&&SOCIAL_DELETE_ANNOUNCEMENT==101&&SOCIAL_REQUEST_HANDLE==102&&SOCIAL_SET_AVATAR_GIF==103&&SOCIAL_REPORT_KILL==112&&SOCIAL_REQUEST_IDENTIFIER==115&&SOCIAL_REMOVE_IDENTIFIER==116&&SOCIAL_CLAIM_CLAN==119&&SOCIAL_SET_CLAN_TAGS==120&&SOCIAL_DELETE_BOARD==121&&SOCIAL_UNBOT_SCORE_ENTRY==122&&SOCIAL_SET_PUBLIC_ACCESS==123&&SOCIAL_SET_PROFILE_BANNER==125&&SOCIAL_SET_PROFILE_ACCENT==126&&SOCIAL_APPROVE_SCORE==127&&SOCIAL_BAN_RESERVED==130&&SOCIAL_CLAIM_CLAN_MAIL==132&&SOCIAL_REVEAL_INSIGHTS==133&&SOCIAL_SHARE_CLIP==134&&SOCIAL_SET_CLAN_REGION==135&&SOCIAL_NOTICE_BOARD_SEEN==138&&SOCIAL_SET_CLAN_MARKER==140&&SOCIAL_USE_ITEM==160&&SOCIAL_SWAP_QUEST==163&&SOCIAL_BUY_TAG_SLOT==170&&SOCIAL_SET_LINK_PERMISSION==171&&SOCIAL_REPORT_LINK==172&&SOCIAL_REACT==177&&SOCIAL_CLEAR_REACTIONS==178&&SOCIAL_CLAN_EMOJI==179&&SOCIAL_BUY_EMOJI_SLOT==180&&SOCIAL_STICKER==181&&SOCIAL_SEND_STICKER==182&&SOCIAL_LINK_REPORT_REQUEST==13,"social actions out of step with the server");
typedef struct social_command {
  social_action action; social_id user_id, team_id, item_id; social_channel channel;
  int value, settings_flags; int64_t duration_seconds; const char *text, *code, *asset; social_profile presence;
  social_id reply_id; // SOCIAL_SEND_MESSAGE: the message this one replies to, 0 for none (backend replies.go)
  const char *effect; // SOCIAL_SEND_MESSAGE: a VIP member's effect for the whole message, NULL for none (backend chat_effects.go)
  const char *secret; // a password: SOCIAL_CREATE_ACCOUNT, SOCIAL_LOGIN_PASSWORD and SOCIAL_SET_PASSWORD
  bool confirm_all; // SOCIAL_SEND_ANNOUNCEMENT: the sender confirmed sending to all users
  bool as_staff; // a chat message of any kind sent as the STAFF account (backend staff_send.go); sent only when true
} social_command;
#define SOCIAL_PARTY_FLAG_PUBLIC 1
#define SOCIAL_PARTY_FLAG_ANY_INVITE 2
#define SOCIAL_PARTY_FLAG_DESTROY 4
typedef struct social_session { unsigned char bootstrap_hash[32]; social_id user_id; char token[65]; } social_session;
struct social_service;
typedef struct social_provider {
  bool (*start)(struct social_service*, const social_session*);
  void (*poll)(struct social_service*);
  bool (*execute)(struct social_service*, const social_command*);
  void (*stop)(struct social_service*);
} social_provider;
typedef struct social_service {
  const social_provider* provider; void* state; social_snapshot cache;
  social_session session; char error[256]; unsigned debug_slot;
  char invite_code[65];bool invite_required;
  bool email_login; // The server can mail login codes.
  bool endpoint_developer; // Session-only authority retained while a developer-initiated backend switch reconnects.
  bool connecting;uint64_t global_chat_cooldown_until;
  bool uncounted_game; // the mobile app is in the counted game: the server leaves this client's game out
  bool auth_required;
  bool in_use_elsewhere; // the mobile app is using this account: the server refuses this client until it closes
  bool unofficial_client; // the server refuses builds that are not the signed release (backend/official_builds.go)
  bool interaction_nearby;
  bool quiet; // In a game with nothing social on screen: snapshots are fetched far less often.
  uint64_t announcement_feedback_revision;bool announcement_feedback_error;char announcement_feedback[256];char feedback[256]; bool feedback_error,feedback_quiet,active_clan_pending; uint64_t feedback_revision;
  int feedback_action; // the command the latest feedback answers (reward animations, ui/reward_fx.inc)
  uint64_t decoration_feedback_revision;bool decoration_feedback_error;
  social_id feedback_announcement_id; // the mail claim answered by this feedback, if any
  social_id search_ids[SOCIAL_USERS];size_t search_count,search_total;char search_query[64];bool search_pending;
  // Messages are fetched in pages: the latest chat_page of every conversation, and chat_depth of the one being
  // scrolled back through (chat_channel, chat_target). Set chat_dirty after changing them to fetch at once.
  int chat_page,chat_channel,chat_depth;social_id chat_target;bool chat_dirty;
  int market_tab,market_page; // tab 0 fetches the badge only, 1 through 4 fetch Market pages
  social_wanted wanted;uint64_t want_until[SOCIAL_WANT_COUNT];bool want_fresh;
 social_id directory_ids[SOCIAL_DIRECTORY_USERS],directory_hash_ids[SOCIAL_DIRECTORY_HASH];uint16_t directory_hash_slots[SOCIAL_DIRECTORY_HASH];social_profile* directory_profiles;size_t directory_capacity;size_t directory_count,directory_total;int directory_region,directory_offset;bool directory_pending,directory_ready;
} social_service;
void social_service_init(social_service*);
void social_service_reset_directory(social_service*,int region);
// A page showing this section is open: it comes with the snapshots for a few seconds after the last call.
void social_service_want(social_service*,social_want section);
bool social_service_wanted(const social_service*,social_want section);
const social_message* social_pending_message(const social_service*, size_t index, bool music);
social_id social_post_row_id(const social_service*, social_id id, bool music);
// The players looked up and not in the snapshot, to ask for: up to max ids, written as "id,id,...".
void social_wanted_list(social_wanted*,char* out,size_t size,int max);
void social_wanted_clear(social_wanted*);
// Stops the provider and reconnects with the selected account slot.
void social_service_restart(social_service*);
bool social_service_can_set_endpoint(const social_service*);
bool social_service_set_endpoint(social_service*,const char* origin);
void social_service_poll(social_service*);
void social_service_destroy(social_service*);
const social_snapshot* social_service_get(const social_service*);
bool social_service_execute(social_service*, const social_command*);
// The developer-only partner dashboard is fetched separately from the signed-in account.
void social_remote_watch_partner(social_service*, social_id user);
const social_snapshot* social_remote_partner_view(social_service*, social_id user, bool* failed);
// On-demand original image; borrowed until the next poll or target change.
const char* social_remote_avatar(social_service*, social_id user);
// The address of a path on the social server, for a request of the interface's own (signed with the session's
// token). False without a secure connection to one.
bool social_remote_address(social_service*, const char* path, char* out, size_t size);
// Same single fetch slot as avatars: the enlarged preview of a listed stream.
const char* social_remote_stream_picture(social_service*, social_id stream);
// A linked site's icon (backend link_preview.go): NULL while fetched, "" for none, else a 64 x 64 PNG in base64.
const char* social_remote_link_icon(social_service*, const char* host);
const social_profile* social_get_profile(const social_snapshot*, social_id);
const social_team* social_get_team(const social_snapshot*, social_id);
const social_snake_tag* social_get_tag(const social_snapshot*, social_id);
const social_membership* social_get_membership(const social_snapshot*, social_id team, social_id user);
bool social_is_suspended(const social_membership*);
bool social_are_friends(const social_snapshot*, social_id, social_id);
bool social_can_manage(const social_snapshot*, social_id team, social_id actor, social_id target, social_action);
bool social_can_invite(const social_snapshot*, social_id team, social_id actor);
bool social_field_visible(const social_profile*, social_id viewer, social_private_field field);
bool social_blocked_by(const social_snapshot*,social_id owner,social_id target);
const social_mute* social_chat_mute(const social_snapshot*,social_id user,social_channel);
bool social_same_clan(const social_snapshot*,social_id a,social_id b);
bool social_identity_save_real(const social_session*);
bool social_identity_save_real_slot(const social_session*, unsigned slot);
bool social_identity_forget_real_slot(unsigned slot);
#define SOCIAL_DEBUG_ACCOUNTS 8
#define SOCIAL_DEFAULT_ENDPOINT "https://api.slither-social.com"
#define SOCIAL_ENDPOINT_MAX 192
bool social_endpoint_valid(const char* origin);
bool social_identity_set_server(const char* origin);
// Reads the developer override, then app/res/config/social_server.cfg.
void social_identity_server(char* url,size_t size);
unsigned social_identity_debug_slot(void);
bool social_identity_debug_read(unsigned slot, social_session*);
bool social_identity_debug_select(unsigned slot);
int social_identity_debug_free_slot(void);
extern const social_provider social_remote_provider;
// What the game sees of its server as a proof (backend rivalless.go: its minimap and top ten, JSON), sent once with
// the next presence report; "" or NULL for none.
void social_set_seen_proof(const char* json);
// A random id this installation keeps under app/res/user, sent with Social requests (social_identity.c).
const char* social_device_id(void);
#endif
