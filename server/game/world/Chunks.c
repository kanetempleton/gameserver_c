#include "Chunks.h"
#include "TileLib.h"
#include "../../util/text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>

#define MAP_DIR "data/map"
#define CACHE_BUCKETS 1024

typedef struct CachedChunk {
    int section;
    int tiles[CHUNK_TILES];
    int hasData;
    char creator[13];
    struct CachedChunk* next;
} CachedChunk;

static CachedChunk* cache[CACHE_BUCKETS];

int chunk_sectionOf(int x, int y) {
    return computeMapDataSection(x, y);
}

int chunk_sectionAt(int cx, int cy) {
    return 100000000 + (cx + 714) * 10000 + (cy + 833);
}

int chunk_coords(int section, int* cx, int* cy) {
    int rest = section - 100000000;
    if (rest < 0)
        return 0;
    int x = rest / 10000 - 714;
    int y = rest % 10000 - 833;
    if (x < 0 || y < 0 || x * MAP_WIDTH >= WORLD_MAX_COORD || y * MAP_HEIGHT >= WORLD_MAX_COORD)
        return 0;
    if (chunk_sectionAt(x, y) != section)
        return 0;
    *cx = x;
    *cy = y;
    return 1;
}

void tileCode(int id, char* out) {
    static const char* digits = "0123456789abcdefghijklmnopqrstuvwxyz";
    if (id < 0 || id > TILE_MAX_ID)
        id = 0;
    out[0] = digits[(id / 1296) % 36];
    out[1] = digits[(id / 36) % 36];
    out[2] = digits[id % 36];
    out[3] = '\0';
}

static int isCodeChar(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z');
}

/* Reads a map file. Older files contain stray bytes after the 12th row and
 * the odd pair of codes written without a space; both are handled. */
static void loadChunkFile(CachedChunk* c) {
    char path[64];
    snprintf(path, sizeof(path), MAP_DIR "/%d.txt", c->section);
    memset(c->tiles, 0, sizeof(c->tiles));
    c->hasData = 0;
    c->creator[0] = '\0';
    char buf[4096];
    if (readFileInto(path, buf, sizeof(buf)) < 0)
        return;
    int n = 0;
    char* save = NULL;
    for (char* tok = strtok_r(buf, " \t\r\n", &save); tok && n < CHUNK_TILES; tok = strtok_r(NULL, " \t\r\n", &save)) {
        size_t len = strlen(tok);
        if (len % 3 != 0)
            continue;                        /* junk */
        int ok = 1;
        for (size_t i = 0; i < len; i++)
            ok = ok && isCodeChar(tok[i]);
        if (!ok)
            continue;
        for (size_t i = 0; i < len && n < CHUNK_TILES; i += 3) {
            char code[4] = {tok[i], tok[i + 1], tok[i + 2], '\0'};
            c->tiles[n++] = (int)strtol(code, NULL, 36);
        }
    }
    for (int i = 0; i < CHUNK_TILES; i++) {
        if (c->tiles[i] != 0)
            c->hasData = 1;
    }
    snprintf(path, sizeof(path), MAP_DIR "/%d.meta", c->section);
    char meta[128];
    if (readFileInto(path, meta, sizeof(meta)) > 0) {
        char who[32];
        if (sscanf(meta, "creator %31s", who) == 1)
            snprintf(c->creator, sizeof(c->creator), "%.12s", who);
    }
}

static CachedChunk* getChunk(int section) {
    unsigned b = ((unsigned)section * 2654435761u) % CACHE_BUCKETS;
    for (CachedChunk* c = cache[b]; c != NULL; c = c->next) {
        if (c->section == section)
            return c;
    }
    CachedChunk* c = calloc(1, sizeof(CachedChunk));
    c->section = section;
    loadChunkFile(c);
    c->next = cache[b];
    cache[b] = c;
    return c;
}

const int* chunk_tiles(int section) { return getChunk(section)->tiles; }
int chunk_hasData(int section) { return getChunk(section)->hasData; }
const char* chunk_creator(int section) { return getChunk(section)->creator; }

void chunk_mapString(int section, char* out) {
    const int* t = chunk_tiles(section);
    for (int i = 0; i < CHUNK_TILES; i++)
        tileCode(t[i], out + 3 * i);
    out[CHUNK_DATA_LEN] = '\0';
}

int chunk_tileAt(int x, int y) {
    if (x < 0 || y < 0 || x >= WORLD_MAX_COORD || y >= WORLD_MAX_COORD)
        return 11;                           /* outside the world: a wall */
    const int* t = chunk_tiles(chunk_sectionOf(x, y));
    return t[(y % MAP_HEIGHT) * MAP_WIDTH + (x % MAP_WIDTH)];
}

int chunk_save(int section, const char* data, const char* creator, char* err, int errLen) {
    int cx, cy;
    if (!chunk_coords(section, &cx, &cy)) {
        snprintf(err, errLen, "That isn't a valid map chunk.");
        return -1;
    }
    if (strlen(data) != CHUNK_DATA_LEN) {
        snprintf(err, errLen, "The map data was the wrong size.");
        return -1;
    }
    int tiles[CHUNK_TILES];
    for (int i = 0; i < CHUNK_TILES; i++) {
        char code[4] = {data[3 * i], data[3 * i + 1], data[3 * i + 2], '\0'};
        if (!isCodeChar(code[0]) || !isCodeChar(code[1]) || !isCodeChar(code[2])) {
            snprintf(err, errLen, "The map data had an invalid tile code.");
            return -1;
        }
        tiles[i] = (int)strtol(code, NULL, 36);
        if (tileLib_get(tiles[i]) == NULL) {
            snprintf(err, errLen, "Tile %s isn't in the tile library.", code);
            return -1;
        }
    }
    /* 12 lines of 14 codes */
    char out[CHUNK_DATA_LEN + CHUNK_TILES + 16];
    size_t len = 0;
    for (int i = 0; i < CHUNK_TILES; i++) {
        char code[4];
        tileCode(tiles[i], code);
        len += snprintf(out + len, sizeof(out) - len, "%s%c", code, (i % MAP_WIDTH == MAP_WIDTH - 1) ? '\n' : ' ');
    }
    char path[64];
    snprintf(path, sizeof(path), MAP_DIR "/%d.txt", section);
    makeDirs(MAP_DIR);
    if (writeFileAtomic(path, out) != 0) {
        snprintf(err, errLen, "The server couldn't save the map.");
        return -1;
    }
    CachedChunk* c = getChunk(section);
    int wasBlank = !c->hasData;
    memcpy(c->tiles, tiles, sizeof(tiles));
    c->hasData = 0;
    for (int i = 0; i < CHUNK_TILES; i++) {
        if (tiles[i] != 0)
            c->hasData = 1;
    }
    if (wasBlank && c->creator[0] == '\0' && creator != NULL && c->hasData) {
        snprintf(c->creator, sizeof(c->creator), "%s", creator);
        char meta[64];
        snprintf(meta, sizeof(meta), "creator %s\n", creator);
        snprintf(path, sizeof(path), MAP_DIR "/%d.meta", section);
        writeFileAtomic(path, meta);
    }
    return 0;
}

int chunk_list(int* out, int max) {
    DIR* d = opendir(MAP_DIR);
    if (d == NULL)
        return 0;
    int n = 0;
    struct dirent* e;
    while ((e = readdir(d)) != NULL && n < max) {
        const char* name = e->d_name;
        size_t len = strlen(name);
        if (len < 5 || strcmp(name + len - 4, ".txt") != 0)
            continue;
        int digits = 1;
        for (size_t i = 0; i < len - 4; i++)
            digits = digits && isdigit((unsigned char)name[i]);
        if (!digits || len - 4 > 10)
            continue;
        int sec = (int)strtol(name, NULL, 10);
        int cx, cy;
        if (chunk_coords(sec, &cx, &cy) && chunk_hasData(sec))
            out[n++] = sec;
    }
    closedir(d);
    return n;
}
