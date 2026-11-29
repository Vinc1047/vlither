#ifndef FUN_BACKGROUND_H
#define FUN_BACKGROUND_H

#include <stdbool.h>

// The Food Village (Cosmetic Fun): a game background that comes with the game. The homes of the little
// foods, with a snake going through them. It is kept dim, so that what is played on it stays easy to see,
// and it repeats without a seam. The picture is made by the game itself and kept in a file of its own.
#define FUN_VILLAGE_FILE "app/res/user/food-village.png"
#define FUN_VILLAGE_SIZE 1024
// Makes sure the file is there (written anew once every time the game runs).
bool fun_village_ensure(void);
// The picture itself, FUN_VILLAGE_SIZE pixels a side, four bytes a pixel (red, green, blue, 255).
const unsigned char* fun_village_pixels(void);

#endif
