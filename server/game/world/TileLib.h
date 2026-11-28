#ifndef H_TILELIB
#define H_TILELIB
/* The tile library: every tile that can be placed on the map.
 *
 *  data/tiles/tiles.txt      one line per tile: <id> <walk,slow,dps,swim> <creator> <name...>
 *  data/tiles/art/<id>.txt   32x32 pixel art for player-made tiles
 *
 * Built-in tiles (ids below TILE_FIRST_CUSTOM) are drawn from PNGs that
 * ship with the client; player-made tiles carry their own pixel art.
 * Tile ids are written into map files as 3 base-36 characters. */

#define TILE_NAME_MAX 20
#define TILE_FIRST_CUSTOM 1000
#define TILE_MAX_ID 46655            /* "zzz" */
#define TILE_MAX_COUNT 4000
#define TILE_MAX_SLOW 9              /* slowness level: each level adds one step's time */
#define TILE_MAX_DPS 99              /* damage per second while standing on it */

typedef struct {
    int id;
    int walkable;
    int slow;                        /* slowness 0-9: walking off it takes (1 + slow) steps' time.
                                        Solid tiles count as infinitely slow. */
    int dps;                         /* damage per second while standing on it */
    int swim;                        /* you swim here: uses up Cardio, then you drown */
    int custom;                      /* has pixel art (player-made) */
    char name[TILE_NAME_MAX + 1];
    char creator[13];                /* "-" for built-ins */
} TileDef;

void tileLib_init(void);
int tileLib_count(void);
TileDef* tileLib_at(int index);
TileDef* tileLib_get(int id);        /* NULL if unknown */
int tileLib_walkable(int id);        /* unknown tiles are walkable */
int tileLib_safe(int id);            /* walkable, no damage, not water: fine to land on */

typedef struct {
    int walkable, slow, dps, swim;
} TileProps;

/* "walk,slow,dps,swim" (an older client sends just "walk"). 0 if malformed. */
int tileProps_parse(const char* s, TileProps* out);

/* Adds a player-made tile. Returns the new id, or -1 (reason in err). */
int tileLib_create(const char* name, TileProps props, const char* art, const char* creator, char* err, int errLen);

/* Changes a tile. art may be NULL to keep the picture. 0 on success. */
int tileLib_update(int id, const char* name, TileProps props, const char* art, char* err, int errLen);

/* Reads a custom tile's art into out (ART_LEN+1 bytes). 0 on success. */
int tileLib_loadArt(int id, char* out);
#endif
