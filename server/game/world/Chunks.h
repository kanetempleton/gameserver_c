#ifndef H_CHUNKS
#define H_CHUNKS
/* Map chunks ("map sections"): 14x12 tiles each, stored as
 * data/map/<section>.txt (12 lines of 14 base-36 tile codes).
 * data/map/<section>.meta records who built a chunk.
 *
 * Chunks are cached in memory; walking around no longer reads a file for
 * every step. */
#include "../game.h"

#define CHUNK_TILES (MAP_WIDTH * MAP_HEIGHT)
#define CHUNK_DATA_LEN (CHUNK_TILES * 3)
#define WORLD_MAX_COORD 100000

int chunk_sectionOf(int x, int y);                 /* same as computeMapDataSection */
int chunk_sectionAt(int cx, int cy);               /* chunk coordinates -> section */
int chunk_coords(int section, int* cx, int* cy);   /* 0 if the section isn't a valid world chunk */

const int* chunk_tiles(int section);               /* CHUNK_TILES tile ids (all 0 if never built) */
int chunk_hasData(int section);                    /* built: has at least one non-empty tile */
const char* chunk_creator(int section);            /* "" for unknown / older chunks */
void chunk_mapString(int section, char* out);      /* CHUNK_DATA_LEN+1 bytes */
int chunk_tileAt(int x, int y);

/* Validates and stores a chunk. Every tile must be in the tile library.
 * Records creator the first time a chunk is built. 0 on success. */
int chunk_save(int section, const char* data, const char* creator, char* err, int errLen);

/* Lists every built chunk. Returns how many were written to out. */
int chunk_list(int* out, int max);

void tileCode(int id, char* out4);                 /* 3 base-36 chars + NUL */
#endif
