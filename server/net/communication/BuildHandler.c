#include "BuildHandler.h"
#include "Codes.h"
#include "SendMessage.h"
#include "../../game/game.h"
#include "../../game/world/Chunks.h"
#include "../../game/world/TileLib.h"
#include "../../game/world/NpcLib.h"
#include "../../game/map/MapData.h"
#include "Combat.h"
#include "../../util/text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

/* Players who built a chunk may keep editing it. Set to 0 to make every
 * built chunk admin-only, even for the person who built it. */
#define CREATORS_KEEP_EDITING 1

#define MAX_NPCS_PER_CHUNK 12
#define EDIT_COOLDOWN 2.0
#define CREATE_COOLDOWN 8.0      /* seconds between new tiles/NPC types */
#define SAVE_COOLDOWN 1.0
#define SPAWN_COOLDOWN 1.0
#define WORLDMAP_COOLDOWN 3.0
#define TRAVEL_COOLDOWN 2.0

enum { EDIT_BLANK = 0, EDIT_YOURS = 1, EDIT_ADMIN = 2, EDIT_LOCKED = 3 };

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

int playerIsAdmin(const char* name) {
    const char* admins = getenv("GAME_ADMINS");
    if (admins == NULL || *admins == '\0')
        return 0;
    char list[256];
    snprintf(list, sizeof(list), "%s", admins);
    char* save = NULL;
    for (char* tok = strtok_r(list, ", ", &save); tok != NULL; tok = strtok_r(NULL, ", ", &save)) {
        if (strcmp(tok, name) == 0)
            return 1;
    }
    return 0;
}

static void sendf(Player* p, const char* fmt, ...) {
    static char buf[8192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    messageToClient(*(p->playerFd), buf);
}

static void result(Player* p, int ok, const char* kind, int id, const char* fmt, ...) {
    char msg[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    sendf(p, BUILD_RESULT SPLIT "%d" SPLIT "%s" SPLIT "%d" SPLIT "%s", ok, kind, id, msg);
}

static int sectionOfPlayer(Player* p) {
    return computeMapDataSection(*(p->absX), *(p->absY));
}

/* Calls fn for every logged-in player standing in section (or everyone if
 * section is 0). */
static void forPlayersIn(int section, void (*fn)(Player*, void*), void* arg) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player* p = mainGame->players[i];
        if (p == NULL || !*(p->loggedIn))
            continue;
        if (section == 0 || sectionOfPlayer(p) == section)
            fn(p, arg);
    }
}

static int editRights(Player* me, int section) {
    if (playerIsAdmin(me->playerName))
        return EDIT_ADMIN;
    if (!chunk_hasData(section))
        return EDIT_BLANK;
    if (CREATORS_KEEP_EDITING && strcmp(chunk_creator(section), me->playerName) == 0)
        return EDIT_YOURS;
    return EDIT_LOCKED;
}

static int canManageNpc(Player* p, Npc* n) {
    return playerIsAdmin(p->playerName) || strcmp(n->spawner, p->playerName) == 0;
}

/* ---------------- messages ---------------- */

void sendChunkStatus(Player* p) {
    int sec = sectionOfPlayer(p);
    int rights = editRights(p, sec);
    const char* by = chunk_creator(sec);
    sendf(p, CHUNK_STATUS SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%s",
          sec, rights != EDIT_LOCKED, rights, playerIsAdmin(p->playerName), *by ? by : "-");
}

static void sendNpcTo(Player* p, Npc* n) {
    sendf(p, NPC_HERE SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d%d" SPLIT "%d" SPLIT "%d" SPLIT "%s" SPLIT "%s",
          n->spawnKey, *(n->npcID), npcX(n), npcY(n), *(n->powerLevel),
          *(n->options[0]), *(n->options[1]), n->hasDialogue, canManageNpc(p, n), n->spawner, npcName(n));
}

static void sendNpcCb(Player* p, void* arg) { sendNpcTo(p, (Npc*)arg); }

/* everyone in its chunk sees it (it moved, or came back to life) */
void announceNpc(Npc* n) {
    forPlayersIn(computeMapDataSection(npcX(n), npcY(n)), sendNpcCb, n);
}

void sendNpcsInSection(Player* p) {
    int sec = sectionOfPlayer(p);
    for (int i = 0; i < *(mainGame->nextNPCId); i++) {
        Npc* n = mainGame->npcs[i];
        if (n != NULL && !n->dead && computeMapDataSection(npcX(n), npcY(n)) == sec)
            sendNpcTo(p, n);
    }
}

void sendLoginNotice(Player* p) {
    sendInfoMessage(p, "Welcome! This world is built by its players.");
    sendInfoMessage(p, "To build, open the wrench tab (top right) and click Open Map Editor.");
    sendInfoMessage(p, "Blank chunks: anyone can build. Built: admins only.");
    sendInfoMessage(p, "Map icon (top right) shows the whole world.");
}

static void sendTileCatalog(Player* p, int onlyId) {
    char buf[3600];
    size_t len = 0;
    for (int i = 0; i < tileLib_count(); i++) {
        TileDef* t = tileLib_at(i);
        if (onlyId >= 0 && t->id != onlyId)
            continue;
        char entry[96];
        int el = snprintf(entry, sizeof(entry), "%d,%d,%d,%d,%d,%d,%s,%s", t->id, t->walkable, t->custom,
                          t->slow, t->dps, t->swim, t->creator, t->name);
        if (len + el + 2 > sizeof(buf)) {
            sendf(p, TILE_CATALOG SPLIT "%s", buf);
            len = 0;
        }
        len += snprintf(buf + len, sizeof(buf) - len, "%s%s", len ? "|" : "", entry);
    }
    if (len)
        sendf(p, TILE_CATALOG SPLIT "%s", buf);
}

static void sendNpcCatalog(Player* p, int onlyId) {
    char buf[3600];
    size_t len = 0;
    for (int i = 0; i < npcLib_count(); i++) {
        NpcDef* d = npcLib_at(i);
        if (onlyId >= 0 && d->id != onlyId)
            continue;
        char entry[128];
        int el = snprintf(entry, sizeof(entry), "%d,%d,%d,%d%d,%d,%d,%d,%d,%d,%d,%s,%s", d->id, d->level, d->hp,
                          d->options[0], d->options[1], d->hasArt, d->wander, d->cross, d->maxHit, d->def, d->respawn,
                          d->creator, d->name);
        if (len + el + 2 > sizeof(buf)) {
            sendf(p, NPC_CATALOG SPLIT "%s", buf);
            len = 0;
        }
        len += snprintf(buf + len, sizeof(buf) - len, "%s%s", len ? "|" : "", entry);
    }
    if (len)
        sendf(p, NPC_CATALOG SPLIT "%s", buf);
}

static void sendTileCatalogCb(Player* p, void* arg) { sendTileCatalog(p, *(int*)arg); }
static void sendTileArtCb(Player* p, void* arg) {
    char art[ART_LEN + 1];
    if (tileLib_loadArt(*(int*)arg, art) == 0)
        sendf(p, TILE_ART SPLIT "%d" SPLIT "%s", *(int*)arg, art);
}
static void sendNpcArtCb(Player* p, void* arg) {
    char art[ART_LEN + 1];
    if (npcLib_loadArt(*(int*)arg, art) == 0)
        sendf(p, NPC_ART SPLIT "%d" SPLIT "%s", *(int*)arg, art);
}
static void sendNpcsCb(Player* p, void* arg) { (void)arg; sendNpcsInSection(p); }
static void sendNpcCatalogCb(Player* p, void* arg) { sendNpcCatalog(p, *(int*)arg); }

static void sendMapCb(Player* p, void* arg) {
    sendMapToPlayer(mainGame, p, 5, (char*)arg);
    sendChunkStatus(p);
}

static void sendNpcGoneCb(Player* p, void* arg) {
    sendf(p, NPC_GONE SPLIT "%d", *(int*)arg);
}

/* ---------------- actions ---------------- */

static int cooldown(Player* me, double* last, double secs, const char* what) {
    double t = now();
    if (t - *last < secs) {
        result(me, 0, "wait", 0, "Slow down - you can %s again in a moment.", what);
        return 1;
    }
    *last = t;
    return 0;
}

static void doSaveChunk(Player* me, char** w, int n) {
    if (n < 5)
        return;
    int sec = (int)strtol(w[3], NULL, 10);
    if (sec != sectionOfPlayer(me)) {
        result(me, 0, "map", sec, "You walked into another chunk - your edits weren't saved.");
        return;
    }
    if (editRights(me, sec) == EDIT_LOCKED) {
        result(me, 0, "map", sec, "This chunk is already built. Only admins can change it.");
        return;
    }
    if (cooldown(me, &me->lastSaveAt, SAVE_COOLDOWN, "save"))
        return;
    char err[128];
    if (chunk_save(sec, w[4], me->playerName, err, sizeof(err)) != 0) {
        result(me, 0, "map", sec, "%s", err);
        return;
    }
    printf("%s saved map chunk %d\n", me->playerName, sec);
    char data[CHUNK_DATA_LEN + 1];
    chunk_mapString(sec, data);
    forPlayersIn(sec, sendMapCb, data);       /* everyone here sees it right away */
    result(me, 1, "map", sec, "Chunk saved!");
}

static void doCreateTile(Player* me, char** w, int n) {
    if (n < 6)
        return;
    if (cooldown(me, &me->lastCreateAt, CREATE_COOLDOWN, "create"))
        return;
    char err[128];
    TileProps props;
    if (!tileProps_parse(w[3], &props)) {
        result(me, 0, "tile", 0, "Those tile settings didn't come through right.");
        return;
    }
    int id = tileLib_create(w[4], props, w[5], me->playerName, err, sizeof(err));
    if (id < 0) {
        me->lastCreateAt = -1000;               /* don't punish a typo */
        result(me, 0, "tile", 0, "%s", err);
        return;
    }
    printf("%s created tile %d (%s)\n", me->playerName, id, w[4]);
    forPlayersIn(0, sendTileCatalogCb, &id);
    sendf(me, TILE_ART SPLIT "%d" SPLIT "%s", id, w[5]);
    result(me, 1, "tile", id, "Tile '%s' added to the library!", w[4]);
}

static void doCreateNpc(Player* me, char** w, int n) {
    if (n < 8)
        return;
    if (cooldown(me, &me->lastCreateAt, CREATE_COOLDOWN, "create"))
        return;
    const char* ops = w[5];
    int talk = ops[0] == '1';
    int attack = ops[0] && ops[1] == '1';
    char err[128];
    int id = npcLib_create(w[6], atoi(w[3]), atoi(w[4]), talk, attack, w[7], me->playerName, err, sizeof(err));
    if (id < 0) {
        me->lastCreateAt = -1000;
        result(me, 0, "npc", 0, "%s", err);
        return;
    }
    int wander = 0, cross = 0, maxHit = 0, def = 0, respawn = NPC_DEFAULT_RESPAWN;
    if (n > 8 && sscanf(w[8], "%d,%d,%d,%d,%d", &wander, &cross, &maxHit, &def, &respawn) >= 2) {
        npcLib_setMovement(id, wander, cross);
        npcLib_setCombat(id, maxHit, def, respawn);
    }
    printf("%s created NPC type %d (%s)\n", me->playerName, id, w[6]);
    forPlayersIn(0, sendNpcCatalogCb, &id);
    sendf(me, NPC_ART SPLIT "%d" SPLIT "%s", id, w[7]);
    result(me, 1, "npc", id, "'%s' added to the NPC library! Use Spawn NPC to place it.", w[6]);
}

static int mayEdit(Player* me, const char* creator) {
    return playerIsAdmin(me->playerName) || (strcmp(creator, "-") != 0 && strcmp(creator, me->playerName) == 0);
}

/* 559: id, props, name, art or "-" */
static void doEditTile(Player* me, char** w, int n) {
    if (n < 7)
        return;
    int id = atoi(w[3]);
    TileDef* t = tileLib_get(id);
    if (t == NULL) {
        result(me, 0, "tile", 0, "That tile doesn't exist any more.");
        return;
    }
    if (!mayEdit(me, t->creator)) {
        result(me, 0, "tile", 0, "Only admins (or the player who made it) can change '%s'.", t->name);
        return;
    }
    if (cooldown(me, &me->lastEditAt, EDIT_COOLDOWN, "save"))
        return;
    TileProps props;
    if (!tileProps_parse(w[4], &props)) {
        result(me, 0, "tile", 0, "Those tile settings didn't come through right.");
        return;
    }
    const char* art = strcmp(w[6], "-") == 0 ? NULL : w[6];
    char err[128];
    if (tileLib_update(id, w[5], props, art, err, sizeof(err)) != 0) {
        me->lastEditAt = -1000;
        result(me, 0, "tile", 0, "%s", err);
        return;
    }
    printf("%s edited tile %d (%s)\n", me->playerName, id, w[5]);
    forPlayersIn(0, sendTileCatalogCb, &id);
    char fresh[ART_LEN + 1];
    if (tileLib_loadArt(id, fresh) == 0)
        forPlayersIn(0, sendTileArtCb, &id);
    result(me, 1, "tile", id, "Tile '%s' saved!", w[5]);
}

/* 540: id, level, hp, options, name, art or "-" */
static void doEditNpc(Player* me, char** w, int n) {
    if (n < 9)
        return;
    int id = atoi(w[3]);
    NpcDef* d = npcLib_get(id);
    if (d == NULL) {
        result(me, 0, "npc", 0, "That NPC doesn't exist any more.");
        return;
    }
    if (!mayEdit(me, d->creator)) {
        result(me, 0, "npc", 0, "Only admins (or the player who made it) can change '%s'.", d->name);
        return;
    }
    if (cooldown(me, &me->lastEditAt, EDIT_COOLDOWN, "save"))
        return;
    const char* ops = w[6];
    int talk = ops[0] == '1';
    int attack = ops[0] && ops[1] == '1';
    const char* art = strcmp(w[8], "-") == 0 ? NULL : w[8];
    char err[128];
    if (npcLib_update(id, w[7], atoi(w[4]), atoi(w[5]), talk, attack, art, err, sizeof(err)) != 0) {
        me->lastEditAt = -1000;
        result(me, 0, "npc", 0, "%s", err);
        return;
    }
    int wander = d->wander, cross = d->cross, maxHit = d->maxHit, def = d->def, respawn = d->respawn;
    if (n > 9 && sscanf(w[9], "%d,%d,%d,%d,%d", &wander, &cross, &maxHit, &def, &respawn) >= 2) {
        npcLib_setMovement(id, wander, cross);
        npcLib_setCombat(id, maxHit, def, respawn);
    }
    for (int i = 0; i < *(mainGame->nextNPCId); i++) {   /* the placed ones pick up the changes */
        Npc* placed = mainGame->npcs[i];
        if (placed != NULL && *(placed->npcID) == id) {
            refreshNPCFromType(placed);
            if (d->wander == 0 && (npcX(placed) != placed->homeX || npcY(placed) != placed->homeY))
                setNPCCoords(placed, placed->homeX, placed->homeY, npcZ(placed));   /* stopped wandering: go home */
        }
    }
    printf("%s edited NPC type %d (%s)\n", me->playerName, id, w[7]);
    forPlayersIn(0, sendNpcCatalogCb, &id);
    if (art)
        forPlayersIn(0, sendNpcArtCb, &id);
    forPlayersIn(0, sendNpcsCb, NULL);        /* placed ones show the new name and level */
    result(me, 1, "npc", id, "'%s' saved!", w[7]);
}

static int npcsInSection(int sec, int x, int y, int* atTile) {
    int count = 0;
    *atTile = 0;
    for (int i = 0; i < *(mainGame->nextNPCId); i++) {
        Npc* n = mainGame->npcs[i];
        if (n == NULL || computeMapDataSection(npcX(n), npcY(n)) != sec)
            continue;
        count++;
        if (npcX(n) == x && npcY(n) == y)
            *atTile = 1;
    }
    return count;
}

static void doSpawnNpc(Player* me, char** w, int n) {
    if (n < 7)
        return;
    int type = atoi(w[3]), x = atoi(w[4]), y = atoi(w[5]);
    const char* dialogue = w[6];
    int sec = sectionOfPlayer(me);
    if (npcLib_get(type) == NULL) {
        result(me, 0, "spawn", 0, "That NPC isn't in the library.");
        return;
    }
    if (x < 0 || y < 0 || computeMapDataSection(x, y) != sec) {
        result(me, 0, "spawn", 0, "You can only place NPCs in the chunk you're standing in.");
        return;
    }
    if (editRights(me, sec) == EDIT_LOCKED) {
        result(me, 0, "spawn", 0, "This chunk is already built. Only admins can add NPCs here.");
        return;
    }
    int atTile;
    if (npcsInSection(sec, x, y, &atTile) >= MAX_NPCS_PER_CHUNK) {
        result(me, 0, "spawn", 0, "This chunk already has %d NPCs (the most allowed).", MAX_NPCS_PER_CHUNK);
        return;
    }
    if (atTile) {
        result(me, 0, "spawn", 0, "There's already an NPC on that tile.");
        return;
    }
    char err[128];
    int hasDialogue = strcmp(dialogue, "-") != 0;
    if (hasDialogue && !dialogue_valid(dialogue, err, sizeof(err))) {
        result(me, 0, "spawn", 0, "%s", err);
        return;
    }
    if (cooldown(me, &me->lastSpawnAt, SPAWN_COOLDOWN, "place NPCs"))
        return;
    int slot = spawnNPC(mainGame, type, x, y, 0, 0, me->playerName);
    if (slot < 0) {
        result(me, 0, "spawn", 0, "The world has too many NPCs right now.");
        return;
    }
    Npc* npc = mainGame->npcs[slot];
    if (hasDialogue)
        npc->hasDialogue = dialogue_save(npc->spawnKey, dialogue) == 0;
    saveSpawns(mainGame);
    printf("%s placed NPC %d (%s) at %d,%d\n", me->playerName, type, npcName(npc), x, y);
    forPlayersIn(sec, sendNpcCb, npc);
    result(me, 1, "spawn", npc->spawnKey, "Placed %s!", npcName(npc));
}

static Npc* managedNpc(Player* me, const char* keyText, int* slot, const char* kind) {
    Npc* npc = findNpcByKey(mainGame, atoi(keyText), slot);
    if (npc == NULL) {
        result(me, 0, kind, 0, "That NPC isn't here any more.");
        return NULL;
    }
    if (!canManageNpc(me, npc)) {
        result(me, 0, kind, 0, "Only the player who placed %s (or an admin) can change it.", npcName(npc));
        return NULL;
    }
    return npc;
}

static void doRemoveNpc(Player* me, char** w, int n) {
    if (n < 4)
        return;
    int slot;
    Npc* npc = managedNpc(me, w[3], &slot, "remove");
    if (npc == NULL)
        return;
    int key = npc->spawnKey;
    int sec = computeMapDataSection(npcX(npc), npcY(npc));
    char name[50];
    snprintf(name, sizeof(name), "%s", npcName(npc));
    despawnNPC(mainGame, slot);
    dialogue_delete(key);
    saveSpawns(mainGame);
    forPlayersIn(sec, sendNpcGoneCb, &key);
    result(me, 1, "remove", key, "Removed %s.", name);
}

static void doSetDialogue(Player* me, char** w, int n) {
    if (n < 5)
        return;
    int slot;
    Npc* npc = managedNpc(me, w[3], &slot, "dialogue");
    if (npc == NULL)
        return;
    char err[128];
    if (strcmp(w[4], "-") == 0) {
        dialogue_delete(npc->spawnKey);
        npc->hasDialogue = 0;
    } else if (!dialogue_valid(w[4], err, sizeof(err))) {
        result(me, 0, "dialogue", npc->spawnKey, "%s", err);
        return;
    } else {
        npc->hasDialogue = dialogue_save(npc->spawnKey, w[4]) == 0;
    }
    forPlayersIn(computeMapDataSection(npcX(npc), npcY(npc)), sendNpcCb, npc);
    result(me, 1, "dialogue", npc->spawnKey, "Saved what %s says.", npcName(npc));
}

static void doTalk(Player* me, char** w, int n) {
    if (n < 4)
        return;
    Npc* npc = findNpcByKey(mainGame, atoi(w[3]), NULL);
    if (npc == NULL || npc->dead || computeMapDataSection(npcX(npc), npcY(npc)) != sectionOfPlayer(me))
        return;
    int editing = n > 4 && strcmp(w[4], "edit") == 0 && canManageNpc(me, npc);
    if (!editing && (abs(npcX(npc) - *(me->absX)) > 1 || abs(npcY(npc) - *(me->absY)) > 1))
        return;                                    /* you have to stand next to it to talk */
    if (!editing && tutorial_talk(me, npc))
        return;                                    /* the Tour Guide's tutorial */
    char d[DIALOGUE_MAX_LEN + 1];
    if (!npc->hasDialogue || dialogue_load(npc->spawnKey, d, sizeof(d)) != 0) {
        snprintf(d, sizeof(d), "Hi, I'm %s! Nobody has given me anything to say yet.", npcName(npc));
        for (char* c = d; *c; c++) {
            if (strchr(";+|^~\\", *c))
                *c = ' ';
        }
    }
    sendf(me, NPC_DIALOGUE SPLIT "%d" SPLIT "%s", npc->spawnKey, d);
}

static void doWorldMap(Player* me) {
    if (cooldown(me, &me->lastWorldMapAt, WORLDMAP_COOLDOWN, "open the map"))
        return;
    static int secs[20000];
    int count = chunk_list(secs, 20000);
    sendf(me, WORLD_MAP SPLIT "B" SPLIT "%d", count);
    char buf[3700];
    size_t len = 0;
    for (int i = 0; i < count; i++) {
        char data[CHUNK_DATA_LEN + 1];
        chunk_mapString(secs[i], data);
        const char* by = chunk_creator(secs[i]);
        char entry[CHUNK_DATA_LEN + 40];
        int el = snprintf(entry, sizeof(entry), "%d,%s,%s", secs[i], *by ? by : "-", data);
        if (len + el + 2 > sizeof(buf)) {
            sendf(me, WORLD_MAP SPLIT "C" SPLIT "%s", buf);
            len = 0;
        }
        len += snprintf(buf + len, sizeof(buf) - len, "%s%s", len ? "|" : "", entry);
    }
    if (len)
        sendf(me, WORLD_MAP SPLIT "C" SPLIT "%s", buf);
    sendf(me, WORLD_MAP SPLIT "E" SPLIT "%d" SPLIT "%d", *(me->absX), *(me->absY));
}

/* ---------------- wandering NPCs ---------------- */

static int npcOnTile(int x, int y, Npc* except) {
    for (int i = 0; i < *(mainGame->nextNPCId); i++) {
        Npc* o = mainGame->npcs[i];
        if (o != NULL && o != except && !o->dead && npcX(o) == x && npcY(o) == y)
            return 1;
    }
    return 0;
}

/* Called from the game loop. NPCs whose type has "walk N" take a step now
 * and then, staying within N tiles of where they were placed, inside that
 * chunk, and only on tiles no slower than their "thru" value (solid tiles
 * never, other NPCs' tiles never). */
void npcsTick(void) {
    double t = now();
    for (int i = 0; i < *(mainGame->nextNPCId); i++) {
        Npc* n = mainGame->npcs[i];
        if (n == NULL)
            continue;
        NpcDef* d = npcLib_get(*(n->npcID));
        if (d == NULL || d->wander <= 0 || t < n->nextMoveAt || n->dead || npcInCombat(n))
            continue;                                /* fighting NPCs stand their ground */
        n->nextMoveAt = t + 1.0 + (rand() % 3000) / 1000.0;   /* every 1-4 seconds */
        static const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int k = rand() % 4;
        int x = npcX(n) + dirs[k][0], y = npcY(n) + dirs[k][1];
        int sec = computeMapDataSection(n->homeX, n->homeY);
        if (abs(x - n->homeX) > d->wander || abs(y - n->homeY) > d->wander || x < 0 || y < 0)
            continue;
        if (computeMapDataSection(x, y) != sec || npcOnTile(x, y, n))
            continue;
        TileDef* tile = tileLib_get(getTileAt(x, y));
        if (tile != NULL && (!tile->walkable || tile->slow > d->cross))
            continue;
        setNPCCoords(n, x, y, npcZ(n));
        forPlayersIn(sec, sendNpcCb, n);
    }
}

/* teleports a player (travel, respawning) */
void movePlayerTo(Player* me, int x, int y) {
    int oldX = *(me->absX), oldY = *(me->absY);
    int oldSec = sectionOfPlayer(me);
    setPlayerCoords(me, x, y);
    *(me->lastX) = oldX;
    *(me->lastY) = oldY;
    if (computeMapDataSection(x, y) != oldSec)
        removePlayerFromMapSection(mainGame, me, oldSec, 0);
    addPlayerToMapTable(mainGame, me);
    sendPlayerCoordinatesToClient(mainGame, me);
}

static void doTravel(Player* me, char** w, int n) {
    if (n < 4)
        return;
    int sec = atoi(w[3]), cx, cy;
    if (!chunk_coords(sec, &cx, &cy) || !chunk_hasData(sec)) {
        result(me, 0, "travel", 0, "You can only travel to chunks that have been built.");
        return;
    }
    if (sec == sectionOfPlayer(me)) {
        result(me, 0, "travel", 0, "You're already in that chunk.");
        return;
    }
    if (cooldown(me, &me->lastTravelAt, TRAVEL_COOLDOWN, "travel"))
        return;
    /* Land on the safe tile (walkable, not water or lava) closest to the
     * middle that can be reached from the chunk's edges, so nobody gets
     * dropped inside a sealed room or into a lake. */
    const int* tiles = chunk_tiles(sec);
    int open[CHUNK_TILES] = {0}, queue[CHUNK_TILES], qh = 0, qt = 0;
    for (int i = 0; i < CHUNK_TILES; i++) {
        int tx = i % MAP_WIDTH, ty = i / MAP_WIDTH;
        int edge = tx == 0 || ty == 0 || tx == MAP_WIDTH - 1 || ty == MAP_HEIGHT - 1;
        if (edge && tileLib_safe(tiles[i])) {
            open[i] = 1;
            queue[qt++] = i;
        }
    }
    while (qh < qt) {
        int i = queue[qh++], tx = i % MAP_WIDTH, ty = i / MAP_WIDTH;
        int nb[4] = {tx > 0 ? i - 1 : -1, tx < MAP_WIDTH - 1 ? i + 1 : -1,
                     ty > 0 ? i - MAP_WIDTH : -1, ty < MAP_HEIGHT - 1 ? i + MAP_WIDTH : -1};
        for (int k = 0; k < 4; k++) {
            if (nb[k] >= 0 && !open[nb[k]] && tileLib_safe(tiles[nb[k]])) {
                open[nb[k]] = 1;
                queue[qt++] = nb[k];
            }
        }
    }
    int best = -1, bestD = 1 << 30;
    for (int pass = 0; pass < 3 && best < 0; pass++) {
        for (int i = 0; i < CHUNK_TILES; i++) {
            int tx = i % MAP_WIDTH, ty = i / MAP_WIDTH;
            int d = (2 * tx - MAP_WIDTH) * (2 * tx - MAP_WIDTH) + (2 * ty - MAP_HEIGHT) * (2 * ty - MAP_HEIGHT);
            /* reachable and safe, then any safe tile, then anywhere walkable */
            int ok = pass == 0 ? open[i] : pass == 1 ? tileLib_safe(tiles[i]) : tileLib_walkable(tiles[i]);
            if (ok && d < bestD) {
                best = i;
                bestD = d;
            }
        }
    }
    if (best < 0) {
        result(me, 0, "travel", 0, "There's nowhere to stand in that chunk.");
        return;
    }
    movePlayerTo(me, cx * MAP_WIDTH + best % MAP_WIDTH, cy * MAP_HEIGHT + best / MAP_WIDTH);
    result(me, 1, "travel", sec, "Whoosh! You travelled to chunk %d,%d.", cx, cy);
}

int handleBuildAction(Player* me, const char* action, char** w, int n) {
    if (strcmp(action, SAVE_CHUNK) == 0 || strcmp(action, SEND_MAP_EDIT) == 0) doSaveChunk(me, w, n);
    else if (strcmp(action, CREATE_TILE) == 0) doCreateTile(me, w, n);
    else if (strcmp(action, EDIT_TILE) == 0) doEditTile(me, w, n);
    else if (strcmp(action, EDIT_NPC) == 0) doEditNpc(me, w, n);
    else if (strcmp(action, GET_TILE_ART) == 0) {       /* up to 9 ids per request */
        char art[ART_LEN + 1];
        for (int i = 3; i < n; i++) {
            int id = atoi(w[i]);
            if (tileLib_loadArt(id, art) == 0)
                sendf(me, TILE_ART SPLIT "%d" SPLIT "%s", id, art);
        }
    }
    else if (strcmp(action, CREATE_NPC) == 0) doCreateNpc(me, w, n);
    else if (strcmp(action, GET_NPC_ART) == 0) {
        char art[ART_LEN + 1];
        for (int i = 3; i < n; i++) {
            int id = atoi(w[i]);
            if (npcLib_loadArt(id, art) == 0)
                sendf(me, NPC_ART SPLIT "%d" SPLIT "%s", id, art);
        }
    }
    else if (strcmp(action, SPAWN_NPC) == 0) doSpawnNpc(me, w, n);
    else if (strcmp(action, REMOVE_NPC) == 0) doRemoveNpc(me, w, n);
    else if (strcmp(action, SET_DIALOGUE) == 0) doSetDialogue(me, w, n);
    else if (strcmp(action, TALK_TO_NPC) == 0) doTalk(me, w, n);
    else if (strcmp(action, GET_WORLD_MAP) == 0) doWorldMap(me);
    else if (strcmp(action, TRAVEL_TO) == 0) doTravel(me, w, n);
    else if (strcmp(action, GET_CATALOG) == 0) {
        sendTileCatalog(me, -1);
        sendNpcCatalog(me, -1);
    }
    else
        return 0;
    return 1;
}
