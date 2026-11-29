// Uploading a Kill Cam clip to the Clip Repository (the backend's clips.go). The clip stays on the player's PC;
// what goes up is a copy made for it: an MP4 of at most 1080p, at most 30 frames a second (60 for VIP members), its
// index in front so it plays while it loads, and a JPEG picture for its card. Made and sent on a thread of its own,
// encoding is serialized locally and transfers use the backend's global queue.
// Also the files of the Repository's clips, fetched on the same kind of thread.
#ifndef CLIP_UPLOAD_H
#define CLIP_UPLOAD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { CLIP_UPLOAD_IDLE, CLIP_UPLOAD_ENCODING, CLIP_UPLOAD_SENDING, CLIP_UPLOAD_DONE, CLIP_UPLOAD_FAILED, CLIP_UPLOAD_QUEUED };
typedef struct clip_upload_status {
  int stage;
  float progress;     // of the stage, 0 to 1
  char clip[300];     // the clip's file (in the clips folder)
  char key[16];       // once done: the uploaded clip's key
  char error[192];    // once failed: why (the server's words, translated, when it said)
  char title[96];
  int position, wait_seconds;
} clip_upload_status;

// visibility: 0 public, 1 unlisted, 2 private. Adds a background queue item;
// false for a duplicate pending file, a full local queue or a missing session.
bool clip_upload_start(const char* clip_path, const char* title, int visibility, int score, bool vip, bool anonymous);
void clip_upload_get(clip_upload_status* out);
unsigned clip_upload_revision(void);
void clip_upload_get_for(const char* path,clip_upload_status* out);
int clip_upload_snapshot(clip_upload_status* out,int capacity);
void clip_upload_cancel_for(const char* path);
// The upload's copy made without sending it, into folder/upload.mp4 and .jpg ("--clip-upload-test"). 0 when it worked.
int clip_upload_test(const char* clip, const char* folder, bool vip);
void clip_upload_cancel(void);
// A finished (or failed) upload's status is forgotten.
void clip_upload_clear(void);
// The key a clip of the clips folder was uploaded under ("" when it was not), as this PC remembers; and forgetting it
// (deleted on the server).
const char* clip_upload_key(const char* clip_path);
void clip_upload_forget(const char* key);
// The keys of the clips this PC remembers uploading (at most `most`).
int clip_upload_keys(char keys[][16], int most);

// A file fetched over HTTPS into path (a part file first, renamed when complete), on a thread of its own. One at a
// time; progress 0 to 1. clip_fetch_done: 0 still going, 1 done, -1 failed, -2 refused for the hourly clip limit (an unverified account).
bool clip_fetch_start(const char* url, const char* token, const char* path);
float clip_fetch_progress(void);
int clip_fetch_done(void);
void clip_fetch_cancel(void);
#endif
