#include "TileLib.h"
#include "../../util/text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define TILES_FILE "data/tiles/tiles.txt"
#define TILES_ART_DIR "data/tiles/art"

static TileDef tiles[TILE_MAX_COUNT];
static int numTiles = 0;

/* Built-ins: these have PNGs in the client (data/assets/map/<id>.png). */
static const TileDef builtins[] = {
    {0,     1, 0, "Empty",        "-"},
    {1,     1, 0, "Dirt",         "-"},
    {10,    1, 0, "Grass",        "-"},
    {12,    1, 0, "Tall Grass",   "-"},
    {11,    0, 0, "Brick Wall",   "-"},
    {32,    0, 0, "Water",        "-"},
    {46655, 1, 0, "Starry Night", "-"},
    {420,   1, 0, "Wil's Block",  "-"},
};

static void saveCatalog(void) {
    size_t cap = (size_t)numTiles * 64 + 256;
    char* out = malloc(cap);
    size_t len = 0;
    len += snprintf(out + len, cap - len,
        "# Tile library: <id> <walkable 1/0> <creator> <name>\n"
        "# Ids are written to map files in base 36 (10 = 00a). Player-made\n"
        "# tiles keep their 32x32 pixel art in art/<id>.txt.\n");
    for (int i = 0; i < numTiles; i++) {
        len += snprintf(out + len, cap - len, "%d %d %s %s\n",
                        tiles[i].id, tiles[i].walkable, tiles[i].creator, tiles[i].name);
    }
    writeFileAtomic(TILES_FILE, out);
    free(out);
}

void tileLib_init(void) {
    makeDirs(TILES_ART_DIR);
    numTiles = 0;
    FILE* fp = fopen(TILES_FILE, "r");
    if (fp != NULL) {
        char line[256];
        while (fgets(line, sizeof(line), fp) && numTiles < TILE_MAX_COUNT) {
            line[strcspn(line, "\r\n")] = '\0';
            if (line[0] == '#' || line[0] == '\0')
                continue;
            int id, walk, off = 0;
            char creator[32];
            if (sscanf(line, "%d %d %31s %n", &id, &walk, creator, &off) < 3 || off == 0)
                continue;
            if (id < 0 || id > TILE_MAX_ID || tileLib_get(id) != NULL)
                continue;
            TileDef* t = &tiles[numTiles];
            t->id = id;
            t->walkable = walk ? 1 : 0;
            snprintf(t->creator, sizeof(t->creator), "%.12s", creator);
            snprintf(t->name, sizeof(t->name), "%s", line + off);
            t->custom = id >= TILE_FIRST_CUSTOM && id != TILE_MAX_ID;
            numTiles++;
        }
        fclose(fp);
    }
    /* make sure every built-in is present (first run, or an old file) */
    int added = 0;
    for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++) {
        if (tileLib_get(builtins[i].id) == NULL && numTiles < TILE_MAX_COUNT) {
            tiles[numTiles++] = builtins[i];
            added = 1;
        }
    }
    if (added)
        saveCatalog();
    printf("[tiles] %d tiles in the library\n", numTiles);
}

int tileLib_count(void) { return numTiles; }

TileDef* tileLib_at(int index) {
    return (index >= 0 && index < numTiles) ? &tiles[index] : NULL;
}

TileDef* tileLib_get(int id) {
    for (int i = 0; i < numTiles; i++) {
        if (tiles[i].id == id)
            return &tiles[i];
    }
    return NULL;
}

int tileLib_walkable(int id) {
    TileDef* t = tileLib_get(id);
    return t == NULL ? 1 : t->walkable;
}

int tileLib_create(const char* name, int walkable, const char* art, const char* creator, char* err, int errLen) {
    if (!validDisplayName(name, TILE_NAME_MAX)) {
        snprintf(err, errLen, "Tile names are 1-%d letters, numbers or spaces.", TILE_NAME_MAX);
        return -1;
    }
    if (!validArt(art)) {
        snprintf(err, errLen, "That pixel art didn't come through right. Try again.");
        return -1;
    }
    if (artIsBlank(art)) {
        snprintf(err, errLen, "Draw something first - the tile is empty.");
        return -1;
    }
    if (numTiles >= TILE_MAX_COUNT) {
        snprintf(err, errLen, "The tile library is full.");
        return -1;
    }
    for (int i = 0; i < numTiles; i++) {
        if (strcasecmp(tiles[i].name, name) == 0) {
            snprintf(err, errLen, "There's already a tile called '%s'.", tiles[i].name);
            return -1;
        }
    }
    int id = TILE_FIRST_CUSTOM;
    for (int i = 0; i < numTiles; i++) {
        if (tiles[i].id >= id && tiles[i].id < TILE_MAX_ID)
            id = tiles[i].id + 1;
    }
    if (id >= TILE_MAX_ID) {
        snprintf(err, errLen, "Out of tile ids.");
        return -1;
    }
    char path[128];
    snprintf(path, sizeof(path), "%s/%d.txt", TILES_ART_DIR, id);
    if (writeFileAtomic(path, art) != 0) {
        snprintf(err, errLen, "The server couldn't save the tile.");
        return -1;
    }
    TileDef* t = &tiles[numTiles++];
    t->id = id;
    t->walkable = walkable ? 1 : 0;
    t->custom = 1;
    snprintf(t->name, sizeof(t->name), "%s", name);
    snprintf(t->creator, sizeof(t->creator), "%s", creator);
    saveCatalog();
    return id;
}

int tileLib_loadArt(int id, char* out) {
    TileDef* t = tileLib_get(id);
    if (t == NULL || !t->custom)
        return -1;
    char path[128];
    snprintf(path, sizeof(path), "%s/%d.txt", TILES_ART_DIR, id);
    char buf[ART_LEN + 8];
    if (readFileInto(path, buf, sizeof(buf)) < ART_LEN)
        return -1;
    buf[ART_LEN] = '\0';
    if (!validArt(buf))
        return -1;
    memcpy(out, buf, ART_LEN + 1);
    return 0;
}
