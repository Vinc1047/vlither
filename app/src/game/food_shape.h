#ifndef FOOD_SHAPE_H
#define FOOD_SHAPE_H

#include <stdbool.h>

// The player's own food shape (the Custom food shader): a drawing of FOOD_SHAPE_SIZE cells a side. A cell is
// empty (0), in the colour of the food it is drawn for (FOOD_SHAPE_FOOD_COLOR), or in one of the fixed
// colours of food_shape_palette (2 and up). Both gameplay modes share the custom shape library.
// The library keeps named drawings and enable flags; gameplay reads its generated texture atlas.
// FOOD_SHAPE_FILE is the legacy drawing, imported into the library on first use.
#define FOOD_SHAPE_SIZE 128
#define FOOD_SHAPE_FILE "app/res/user/food-drawing.png"
#define FOOD_SHAPE_LIBRARY_FILE "app/res/user/food-shapes.dat"
#define FOOD_SHAPE_ATLAS_FILE "app/res/user/food-shapes.png"
#define FOOD_SHAPE_LIMIT 32
#define FOOD_SHAPE_NAME 64
#define FOOD_SHAPE_ATLAS_GRID 8
#include <stdint.h>
typedef struct food_shape_entry {uint32_t id;bool enabled;char name[FOOD_SHAPE_NAME];unsigned char cells[FOOD_SHAPE_SIZE*FOOD_SHAPE_SIZE];} food_shape_entry;
int food_shape_library_count(void);
int food_shape_library_enabled(void);
const food_shape_entry* food_shape_library_get(int index);
const food_shape_entry* food_shape_library_find(uint32_t id);
uint32_t food_shape_library_store(uint32_t id,const char* name,const unsigned char* cells);
bool food_shape_library_enable(uint32_t id,bool enabled);
bool food_shape_library_delete(uint32_t id);
// Stable pseudo-random atlas slot for a food's identity. Slot 0 is round food when none are enabled.
int food_shape_library_tile(uint32_t key);
float food_shape_rotation(uint32_t key);
bool food_shape_library_ensure(void);
int food_shape_template_count(void);
const char* food_shape_template_key(int index);
void food_shape_template(unsigned char* cells,int index);
#define FOOD_SHAPE_FOOD_COLOR 1
#define FOOD_SHAPE_COLORS 10
// Red, green, blue of each cell value; those of 0 and FOOD_SHAPE_FOOD_COLOR are not used.
extern const unsigned char food_shape_palette[FOOD_SHAPE_COLORS][3];

// The shape a player starts from: a ring around a dot.
void food_shape_default(unsigned char* cells);
// The saved shape, or the default one when there is none (then false).
bool food_shape_load(unsigned char* cells);
bool food_shape_save(const unsigned char* cells);
// Makes sure the library atlas is there for the renderer.
bool food_shape_ensure(void);
// The Scared Face: a drawing that comes with the game (the Food Shader of that name), kept in a file of its
// own beside the player's, which it never touches.
#define FOOD_FACE_FILE "app/res/user/food-scared-face.png"
void food_shape_face(unsigned char* cells);
bool food_shape_face_ensure(void);
// Changes with every save, so the renderer knows to take the file again. Never 0.
unsigned food_shape_revision(void);

// Drawing on the cells. A dot of `size` cells across; a line, a circle's and a rectangle's outline that thick.
void food_shape_dot(unsigned char* cells, int x, int y, int size, unsigned char value);
void food_shape_line(unsigned char* cells, int x0, int y0, int x1, int y1, int size, unsigned char value);
void food_shape_circle(unsigned char* cells, int cx, int cy, float radius, int size, unsigned char value);
void food_shape_rectangle(unsigned char* cells, int x0, int y0, int x1, int y1, int size, unsigned char value);
// Fill: every cell joined to (x, y) that has its value takes `value`: an area closed off by lines is filled.
// An area that already has that value is emptied instead.
void food_shape_fill(unsigned char* cells, int x, int y, unsigned char value);

#endif
