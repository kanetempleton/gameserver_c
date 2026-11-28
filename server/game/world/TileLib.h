#ifndef H_TILELIB
#define H_TILELIB
/* The tile library: every tile that can be placed on the map.
 *
 *  data/tiles/tiles.txt      one line per tile: <id> <walkable> <creator> <name...>
 *  data/tiles/art/<id>.txt   32x32 pixel art for player-made tiles
 *
 * Built-in tiles (ids below TILE_FIRST_CUSTOM) are drawn from PNGs that
 * ship with the client; player-made tiles carry their own pixel art.
 * Tile ids are written into map files as 3 base-36 characters. */

#define TILE_NAME_MAX 20
#define TILE_FIRST_CUSTOM 1000
#define TILE_MAX_ID 46655            /* "zzz" */
#define TILE_MAX_COUNT 4000

typedef struct {
    int id;
    int walkable;
    int custom;                      /* has pixel art (player-made) */
    char name[TILE_NAME_MAX + 1];
    char creator[13];                /* "-" for built-ins */
} TileDef;

void tileLib_init(void);
int tileLib_count(void);
TileDef* tileLib_at(int index);
TileDef* tileLib_get(int id);        /* NULL if unknown */
int tileLib_walkable(int id);        /* unknown tiles are walkable */

/* Adds a player-made tile. Returns the new id, or -1 (reason in err). */
int tileLib_create(const char* name, int walkable, const char* art, const char* creator, char* err, int errLen);

/* Reads a custom tile's art into out (ART_LEN+1 bytes). 0 on success. */
int tileLib_loadArt(int id, char* out);
#endif
