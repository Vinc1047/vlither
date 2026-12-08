#include "file_layout.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_folder(path) _mkdir(path)
#else
#include <sys/stat.h>
#define make_folder(path) mkdir(path, 0755)
#endif

static bool exists(const char* path) {
  FILE* file = fopen(path, "rb");
  if (file) fclose(file);
  return file != NULL;
}

void file_layout_prepare(void) {
  // Not in a folder that is no installation at all (the working directory is wrong).
  if (!exists("app/res/lang/default.lang")) return;
  make_folder("app/res/textures");
  make_folder("app/res/config");
  make_folder("app/res/user");
  // shipped: a file of the game's own. An update brings it to its new place by
  // itself, and the old copy is then only clutter.
  static const struct { const char *from, *to; bool shipped; } moved[] = {
      {"app/res/achievement-tiers.png", "app/res/textures/achievement-tiers.png", true},
      {"app/res/emoji.png", "app/res/textures/emoji.png", true},
      {"app/res/emoji.txt", "app/res/textures/emoji.txt", true},
      {"app/res/flags.png", "app/res/textures/flags.png", true},
      {"app/res/social_server.cfg", "app/res/config/social_server.cfg", false},
      {"app/res/language.cfg", "app/res/config/language.cfg", false},
      {"app/res/servers.txt", "app/res/user/servers.txt", false},
      {"app/res/saved_skins.dat", "app/res/user/saved_skins.dat", false},
      {"app/res/changelog_seen.cfg", "app/res/user/changelog_seen.cfg", false},
      {"app/res/settings-seen.cfg", "app/res/user/settings-seen.cfg", false},
      {"app/res/performance.dat", "app/res/user/performance.dat", false},
      {"app/res/profile-notes.txt", "app/res/user/profile-notes.txt", false},
      {"app/res/game-background.image", "app/res/user/game-background.image", false},
      {"app/res/menu-background.image", "app/res/user/menu-background.image", false},
      {"user.dat", "app/res/user/user.dat", false},
      {"social-highlight-friends.cfg", "app/res/user/social-highlight-friends.cfg", false},
      {"crashlog.txt", "app/res/user/crashlog.txt", false},
      {"hardware.txt", "app/res/user/hardware.txt", false},
      {"app/launcher.cfg", "app/res/config/launcher.cfg", false},
      {"launcher.cfg", "app/res/config/launcher.cfg", false},
  };
  if (!exists("app/res/user/crashlogs")) rename("app/crashlogs", "app/res/user/crashlogs");
  // The social server moved to its own domain. An install still pointed at the old DuckDNS name is
  // pointed at the new one; the login saved for the old name is the same server's and stays valid
  // (see real_path in social_identity.c).
  {
    const char* config = "app/res/config/social_server.cfg";
    char address[256] = "";
    FILE* file = fopen(config, "r");
    if (file) {
      if (!fgets(address, sizeof(address), file)) address[0] = 0;
      fclose(file);
      address[strcspn(address, "\r\n")] = 0;
      if (!strcmp(address, "https://vlither-social.duckdns.org") && (file = fopen(config, "w"))) {
        fputs("https://api.slither-social.com\n", file);
        fclose(file);
      }
    }
  }
  for (size_t i = 0; i < sizeof(moved) / sizeof(moved[0]); i++) {
    if (!exists(moved[i].from)) continue;
    if (!exists(moved[i].to)) rename(moved[i].from, moved[i].to);
    else if (moved[i].shipped) remove(moved[i].from);
  }
}
