#include "MapData.h"
#include "../world/Chunks.h"
#include "../world/TileLib.h"

/* Thin wrappers kept for the older code; the real work is in world/. */

void getMapStringForChunk(int mapid, char* copyTo) {
    chunk_mapString(mapid, copyTo);
}

int getTileAt(int x, int y) {
    return chunk_tileAt(x, y);
}

int tileWalkable(int tile) {
    return tileLib_walkable(tile);
}
