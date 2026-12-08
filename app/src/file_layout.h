// Where the game's files live. Everything under app/res is sorted by kind:
//   fonts/ lang/ shaders/ sfx/ icons/ textures/   what ships with the game
//   config/   settings of this installation (the social server, the language)
//   user/     what the player made or the game recorded for them (skins, notes,
//             backgrounds, the server list, what was seen)
// changelog.txt stays at app/res itself, where the updater knows it.
// The launcher's settings are in config/ and its reports are in user/.
#ifndef FILE_LAYOUT_H
#define FILE_LAYOUT_H
// Call first in main(), before anything reads a file: makes the folders, and
// brings an installation from before the sorting into this layout (each file
// is moved to its new place once; nothing of the player's is ever deleted).
void file_layout_prepare(void);
#endif
