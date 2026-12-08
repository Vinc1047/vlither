// The launcher: what runs when the game is opened. It looks at the computer's
// hardware (is there a graphics card and a driver the game can draw with?),
// says so in a small window, then starts the game as a second process of this
// same program and watches it. A game that ends in a crash is noted in
// crashlog.txt, and the window comes back to say so.
//
// The game process itself records where it crashed (the exception, the place
// in the program, the call stack) in the same file.
//
// With more than one graphics card it asks which one the game should use, until
// told not to ask again; the answer is kept in app/launcher.cfg.
//
// A crash log left by an earlier run is moved to app/crashlogs when the game
// is opened (the 64 newest are kept), so crashlog.txt holds this run's alone.
//
// hardware.txt holds what the last check found. Windows only; elsewhere the
// game simply starts.
#ifndef LAUNCHER_H
#define LAUNCHER_H
#include <stdbool.h>
#include <stddef.h>

#define LAUNCHER_GAME_ARGUMENT "--game"
#define LAUNCHER_CRASH_LOG "app/res/user/crashlog.txt"
#define LAUNCHER_HARDWARE_FILE "app/res/user/hardware.txt"
// The graphics card the game runs on (gpu=<name>) and whether the launcher asks for it at each start (ask=1).
#define LAUNCHER_SETTINGS_FILE "app/res/config/launcher.cfg"

// Call first in main(). True: this process is the game, go on. False: it was
// the launcher and is done; *code is what main() returns.
// "--check-hardware" prints the hardware report and ends, without a window.
// "--crash-test" makes the game process crash as it starts, to try the crash log.
bool launcher_run(int argc, char** argv, int* code);

// The processor's name as the system gives it; "" when it cannot be told.
void launcher_processor_name(char* out, size_t size);

// For the game process, started by the launcher:
// Whether the launcher is watching this game (it can then start it again).
bool launcher_present(void);
// Opens the launcher's graphics card question over the game, as a window of its own.
void launcher_choose_card(void);
// Once per frame while that may be open. True, once, when it was answered with
// another card than the game is running on: the game should then restart.
bool launcher_card_changed(void);
// The game ends and the launcher starts it again: main() returns
// launcher_exit_code(code) once this was asked for.
void launcher_request_restart(void);
int launcher_exit_code(int code);
#endif
