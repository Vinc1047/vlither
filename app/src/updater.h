#ifndef UPDATER_H
#define UPDATER_H

// Client self-update. At startup the client sends its version to the social
// server's /v1/update; when the server holds another version, the files that
// differ are downloaded into update-staging/ (checked against the server's
// SHA-256 of each) and swapped in before the next run. Windows only; other
// platforms, and a run from a source checkout (project.lua in the working
// directory), report UPDATER_IDLE forever.

#include <stdbool.h>

// What is new in a release. It ships like any other file, but a difference
// in it alone never counts as an update, and an install removes the previous
// one first: a release without a changelog leaves none behind.
#define UPDATER_CHANGELOG "app/res/changelog.txt"

typedef enum updater_phase {
  UPDATER_IDLE,
  UPDATER_CHECKING,
  UPDATER_CURRENT,      // nothing to do
  UPDATER_AVAILABLE,    // another version is published; total holds the download size
  UPDATER_DOWNLOADING,
  UPDATER_READY,        // downloaded and verified; installed on the next start
  UPDATER_FAILED        // error names the localization ID of the reason
} updater_phase;

typedef struct updater_status {
  updater_phase phase;
  bool required;                 // must install before another game can start
  bool beta;
  char version[64];              // the server's version
  unsigned long long total, done; // bytes
  double speed;                  // bytes per second
  const char* error;
} updater_status;

// Call first in main(): installs an update staged by an earlier run (then
// relaunches and does not return) and starts the version check.
void updater_startup(void);
void updater_status_get(updater_status* out);
void updater_download(void);
// Startup checks and known mandatory updates block every PC game connection.
bool updater_play_blocked(void);
// Stops a download; the phase returns to UPDATER_AVAILABLE.
void updater_cancel(void);
// Makes updater_finish install the staged update and start the new version.
void updater_restart_on_exit(void);
// Call last in main().
void updater_finish(void);

#endif
