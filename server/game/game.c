#include "game.h"
#include "../net/communication/PlayerHandler.h"
#include "../net/communication/BuildHandler.h"
#include "../net/communication/Combat.h"
#include <stdlib.h>
#include <stdio.h>
#include "../net/communication/ReplyHandler.h"
#include "../net/communication/SendMessage.h"
#include "../util/MutableList.h"
#include "map/MapData.h"
#include <unistd.h>
#include <pthread.h>
#include <string.h>
#include "world/TileLib.h"
#include "world/NpcLib.h"
#include "world/Chunks.h"
#include "../util/text.h"

pthread_mutex_t gameLock;

/* One lock for all game state. It's recursive because request handlers
 * (which hold it) call functions such as removePlayer that also take it. */
void lockGame(void) { pthread_mutex_lock(&gameLock); }
void unlockGame(void) { pthread_mutex_unlock(&gameLock); }

Game* newGame() {
    return (Game*)malloc(sizeof(Game));
}
void initGame(Game* g) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&gameLock,&attr);
    /* The live world lives in data/ (not tracked by git, so `git pull`
     * never fights with it). Anything missing is copied from seed/. */
    seedMissingFiles("seed", "data");
    makeDirs("data/map");
    makeDirs("data/player");
    tileLib_init();
    npcLib_init();
    for (int i = 0; i < MAX_PLAYERS; i++)
        g->players[i] = NULL;
    for (int i = 0; i < MAX_NPCS; i++)
        g->npcs[i] = NULL;
    g->numPlayers = malloc(sizeof(int));
    g->nextPlayerId = malloc(sizeof(int));
    *(g->numPlayers) = 0;
    *(g->nextPlayerId) = 0;
    g->playersByMapSection = newHashMap();
    initHashMap(g->playersByMapSection);

    g->numNPCs = malloc(sizeof(int));
    g->nextNPCId = malloc(sizeof(int));
    *(g->numNPCs)=0;
    *(g->nextNPCId)=0;
    autospawnNPCs(g);
    //actionToPlayersInMapSection(g, printNumber);
}
void deleteGame(Game* g) {
    free(g->numPlayers);
}
void addPlayer(Game* g, char* name, int fd) { //todo make this reject if max players reached
    Player * p = newPlayer();
    initPlayer(p,name,fd,*(g->nextPlayerId));
    printf("adding player %s to game with id %d for sock %d\n",name,*(g->nextPlayerId),fd);
    g->players[*(g->nextPlayerId)]=p;
    *(g->numPlayers)=*(g->numPlayers)+1;
    printf("there are now %d players online\n",*(g->numPlayers));
    registerPlayer(fd,*(g->nextPlayerId),p);
    *(g->nextPlayerId)=*(g->nextPlayerId)+1;
    //loadPlayerInfo(p);
}
void addPlayerToGame(Game* g, Player* p) {
    g->players[*(p->playerId)]=p;
    *(g->players[*(p->playerId)]->loggedIn) = 1;
    *(g->numPlayers)=*(g->numPlayers)+1;
    printf("added player %s to the game. there are now %d players online.\n",p->playerName,*(g->numPlayers));
    //addPlayerToMapTable(g,p);
    //fetchPlayersInMapSection(g,p);
}
void removePlayer(Game* g, int plrid) {
    pthread_mutex_lock(&gameLock);
    if (plrid < 0 || plrid >= MAX_PLAYERS || g->players[plrid] == NULL) {
        pthread_mutex_unlock(&gameLock);
        return;
    }
    printf("removing player %s with id %d from game\n",g->players[plrid]->playerName,plrid); //before it's freed
    *(g->players[plrid]->loggedIn)=0;
    removePlayerFromMapTable(g,g->players[plrid]);
    deletePlayer(g->players[plrid]);
    g->players[plrid]=NULL;
    *(g->numPlayers)=*(g->numPlayers)-1;
    printf("there are now %d players online\n",*(g->numPlayers));
    pthread_mutex_unlock(&gameLock);
}

Player * getPlayer_fd(Game* g,int fd) {
    for (int i=0;i<*(g->nextPlayerId); i++) {
        Player * p = g->players[i];
        if (p!=NULL) {
            if (*(p->playerFd)==fd)
                return p;
        }
    }
    return NULL;
}
Player * getPlayer_id(Game* g, int id) {
    for (int i=0; i<*(g->nextPlayerId); i++) {
        Player * p = g->players[i];
        if (p!=NULL) {
            if (*(p->playerId)==id)
                return p;
        }
    }
    return NULL;
}

Player* getPlayer(Game* g, int plrid) {
    return g->players[plrid];
}

//get a free player ID (slot). IDs are reused after players leave, so the
//players array never overflows. Returns -1 when all MAX_PLAYERS are in use.
//nextPlayerId stays one past the highest slot ever used (loops rely on it).
int fetchID(Game* g) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (g->players[i] == NULL) {
            if (i >= *(g->nextPlayerId))
                *(g->nextPlayerId) = i + 1;
            return i;
        }
    }
    return -1;
}
void logoutPlayer(Game* g, Player* p) {
    //char* nom = g->players[plrid]->playerName;
    pthread_mutex_lock(&gameLock);
    printf("logging out %s\n",p->playerName);
    removePlayerFromMapTable(g,p);
    int id = *(p->playerId);
    deletePlayer(p);
    g->players[id]=NULL;
    *(g->numPlayers)=*(g->numPlayers)-1;
    printf("there are now %d players online\n",*(g->numPlayers));
    pthread_mutex_unlock(&gameLock);
}

int computeMapDataSection(int x, int y) {
    int mapSectionX = x/MAP_WIDTH;
    int mapSectionY = y/MAP_HEIGHT;
    int offsetSectionX = mapSectionX + 714; //(MAX_COORDINATE/MAP_WIDTH);
    int offsetSectionY = mapSectionY + 833; //(MAX_COORDINATE/MAP_HEIGHT);
    int sumPartX =  offsetSectionX * 10000;
    int sumPartY = offsetSectionY + 100000000;
    return sumPartX+sumPartY;
}

void addPlayerToMapTable(Game* g, Player* p) {
    //hashMap_add_enableDuplicates(g->playersByMapSection,computeMapDataSection(*(p->absX),*(p->absY)),*(p->playerId));
    //printMap(g->playersByMapSection);
    int curSec = computeMapDataSection(*(p->absX),*(p->absY));
    if (*(p->inMap)!=curSec) {
        if (*(p->inMap)>=0) {
            hashMap_removeSpecific(g->playersByMapSection,*(p->inMap),*(p->playerId));
        }
        hashMap_add_enableDuplicates(g->playersByMapSection,curSec,*(p->playerId));
        *(p->inMap)=curSec;
    }
}

void removePlayerFromMapTable(Game* g, Player* p) {
    printf("removing %s from map table...\n",p->playerName);
    removePlayerFromMapSection(g,p,computeMapDataSection(*(p->absX),*(p->absY)),1);
    hashMap_removeSpecific(g->playersByMapSection,computeMapDataSection(*(p->absX),*(p->absY)),*(p->playerId));
    *(p->inMap)=-1;
}

void broadcastExistenceInMapSection(Game* g, Player* p, int fromX, int fromY) {
    printf("trying to broadcast\n");
    int sec =  computeMapDataSection(*(p->absX),*(p->absY));

    MutableList* playersInSection = newMutableList();
    initMutableList(playersInSection);
    int plid = hashMap_remove(g->playersByMapSection,sec);
    mutList_addValue(playersInSection,plid);
    while (plid!=-1) {
        printf("plidto:%d\n",plid);
        //mutList_addValue(playersInSection,plid);
        sendPlayerPresenceTo(p,getPlayer(g,plid),fromX,fromY);
        plid = hashMap_remove(g->playersByMapSection,sec);
        mutList_addValue(playersInSection,plid);
    }
    while (!mutList_atEnd(playersInSection))
        hashMap_add_enableDuplicates(g->playersByMapSection,sec,mutList_next(playersInSection));

    deleteMutableList(playersInSection);
    free(playersInSection);
}

void fetchPlayersInMapSection(Game* g, Player* p) {
    int sec = computeMapDataSection(*(p->absX),*(p->absY));
    MutableList* playersInSection = newMutableList();
    initMutableList(playersInSection);
    int plid = hashMap_remove(g->playersByMapSection,sec);
    while (plid!=-1) {
        printf("player in map section: %s\n",getPlayer(g,plid)->playerName);
        mutList_addValue(playersInSection,plid);
        if (plid!=*(p->playerId)) {
            sendPlayerPresenceTo(getPlayer(g,plid),p,*(getPlayer(g,plid)->lastX),*(getPlayer(g,plid)->lastY));
            sendPlayerPresenceTo(p,getPlayer(g,plid),*(p->lastX),*(p->lastY));
        }
        plid = hashMap_remove(g->playersByMapSection,sec);
    }
    while (!mutList_atEnd(playersInSection)) {
        hashMap_add_enableDuplicates(g->playersByMapSection,sec,mutList_next(playersInSection));
    }

    deleteMutableList(playersInSection);
    free(playersInSection);
}

void actionToPlayersInMapSection(Game* g, int sec, void (*action)(), Player* plrArg, void* arg) {
    //(*v)(5);
    MutableList* playersInSection = newMutableList();
    initMutableList(playersInSection);
    int plid = hashMap_remove(g->playersByMapSection,sec);
    while (plid!=-1) {
        //printf("player in map section: %s\n",getPlayer(g,plid)->playerName);
        mutList_addValue(playersInSection,plid);
        if (plrArg!=NULL)
            action(plrArg,getPlayer(g,plid),arg);
        else
            action(getPlayer(g,plid),arg);
        //sendPlayerPresenceTo(getPlayer(g,plid),p,*(getPlayer(g,plid)->lastX),*(getPlayer(g,plid)->lastY));
        //sendPlayerPresenceTo(p,getPlayer(g,plid),*(p->lastX),*(p->lastY));
        plid = hashMap_remove(g->playersByMapSection,sec); //
    }
    while (!mutList_atEnd(playersInSection)) {
        hashMap_add_enableDuplicates(g->playersByMapSection,sec,mutList_next(playersInSection));
    }

    deleteMutableList(playersInSection);
    free(playersInSection);
}

void printNumber(int x) {
    printf("number: %d\n",x);
}

void removePlayerFromMapSection(Game* g, Player* p, int oldSec, int sendCurPos) {
    printf("trying to remove %s from section %d\n",p->playerName,oldSec);
    MutableList* playersInSection = newMutableList();
    initMutableList(playersInSection);
    int plid = hashMap_remove(g->playersByMapSection,oldSec);
    while (plid!=-1) {
        //printf("player in map section: %s\n",getPlayer(g,plid)->playerName);
        mutList_addValue(playersInSection,plid);
        if (plid!=*(p->playerId)) {
            //sendPlayerPresenceTo(getPlayer(g,plid),p,*(getPlayer(g,plid)->lastX),*(getPlayer(g,plid)->lastY));
            //sendPlayerPresenceTo(p,getPlayer(g,plid),*(p->lastX),*(p->lastY));
            if (sendCurPos)
                sendPlayerExitTo(getPlayer(g,plid),*(p->playerId),*(p->absX),*(p->absY));
            else
                sendPlayerExitTo(getPlayer(g,plid),*(p->playerId),*(p->lastX),*(p->lastY));
        }
        plid = hashMap_remove(g->playersByMapSection,oldSec);
    }
    while (!mutList_atEnd(playersInSection)) {
        hashMap_add_enableDuplicates(g->playersByMapSection,oldSec,mutList_next(playersInSection));
    }

    deleteMutableList(playersInSection);
    free(playersInSection);
}

/* ---------------- placed NPCs (data/npc/spawn.txt) ----------------
 * One line per NPC:  <type> <x> <y> <z> <key> <placed by>
 * Older lines only have the first four numbers; they get keys on load. */

#define SPAWN_FILE "data/npc/spawn.txt"

void saveSpawns(Game* g) {
    size_t cap = 256 + (size_t)MAX_NPCS * 64;
    char* out = malloc(cap);
    size_t len = snprintf(out, cap, "# <npc type> <x> <y> <z> <key> <placed by>\n");
    for (int i = 0; i < *(g->nextNPCId); i++) {
        Npc* n = g->npcs[i];
        if (n == NULL)
            continue;
        len += snprintf(out + len, cap - len, "%d %d %d %d %d %s\n",
                        *(n->npcID), n->homeX, n->homeY, npcZ(n), n->spawnKey, n->spawner);
    }
    writeFileAtomic(SPAWN_FILE, out);
    free(out);
}

static int nextSpawnKey(Game* g) {
    int key = 1;
    for (int i = 0; i < *(g->nextNPCId); i++) {
        if (g->npcs[i] != NULL && g->npcs[i]->spawnKey >= key)
            key = g->npcs[i]->spawnKey + 1;
    }
    return key;
}

void autospawnNPCs(Game* g) {
    FILE* fp = fopen(SPAWN_FILE, "r");
    if (fp == NULL) {
        printf("[NPC] Autospawn file not found.\n");
        return;
    }
    char line[256];
    int needKeys = 0;
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] < '0' || line[0] > '9')
            continue;                                   /* comments, EOF */
        int type, x, y, z, key = -1;
        char who[32] = "-";
        int got = sscanf(line, "%d %d %d %d %d %31s", &type, &x, &y, &z, &key, who);
        if (got < 4)
            continue;
        if (got < 5 || key <= 0) {
            key = -1;
            needKeys = 1;
        }
        int slot = spawnNPC(g, type, x, y, z, key, who);
        if (slot >= 0 && key < 0)
            g->npcs[slot]->spawnKey = -1;
    }
    fclose(fp);
    for (int i = 0; i < *(g->nextNPCId); i++) {   /* give older lines keys, in order */
        if (g->npcs[i] != NULL && g->npcs[i]->spawnKey < 0)
            g->npcs[i]->spawnKey = nextSpawnKey(g);
    }
    if (needKeys)
        saveSpawns(g);
    for (int i = 0; i < *(g->nextNPCId); i++) {
        Npc* n = g->npcs[i];
        if (n != NULL) {
            char d[DIALOGUE_MAX_LEN + 1];
            n->hasDialogue = dialogue_load(n->spawnKey, d, sizeof(d)) == 0;
        }
    }
    printf("[NPC] %d NPCs placed in the world\n", *(g->numNPCs));
}

/* Places an NPC. key <= 0 picks a new key. Returns the slot, or -1. */
int spawnNPC(Game* g, int id, int x, int y, int z, int key, const char* spawner) {
    if (npcLib_get(id) == NULL) {
        printf("[NPC] can't spawn unknown type %d\n", id);
        return -1;
    }
    int sid = -1;
    for (int i = 0; i < MAX_NPCS; i++) {
        if (g->npcs[i] == NULL) {
            sid = i;
            break;
        }
    }
    if (sid < 0) {
        printf("[NPC] Max number of NPCs spawned.\n");
        return -1;
    }
    Npc* n = newNPC();
    initNPCFromFile(n, id);
    setNPCCoords(n, x, y, z);
    n->homeX = x;
    n->homeY = y;
    *(n->serverID) = sid;
    n->spawnKey = key > 0 ? key : nextSpawnKey(g);
    snprintf(n->spawner, sizeof(n->spawner), "%s", spawner && *spawner ? spawner : "-");
    g->npcs[sid] = n;
    if (sid >= *(g->nextNPCId))
        *(g->nextNPCId) = sid + 1;
    *(g->numNPCs) = *(g->numNPCs) + 1;
    return sid;
}

void despawnNPC(Game* g, int slot) {
    if (slot < 0 || slot >= MAX_NPCS || g->npcs[slot] == NULL)
        return;
    deleteNPC(g->npcs[slot]);
    g->npcs[slot] = NULL;
    *(g->numNPCs) = *(g->numNPCs) - 1;
}

Npc* findNpcByKey(Game* g, int key, int* slotOut) {
    for (int i = 0; i < *(g->nextNPCId); i++) {
        if (g->npcs[i] != NULL && g->npcs[i]->spawnKey == key) {
            if (slotOut)
                *slotOut = i;
            return g->npcs[i];
        }
    }
    return NULL;
}

void * runGame(void * arg) {
    Game* g = (Game*)arg;
    while (1) { //game loop
        usleep(50000); //20 ticks a second; without this the loop spins a whole CPU core
        pthread_mutex_lock(&gameLock);
        for (int i=0; i<*(g->nextPlayerId); i++) { //process players.. good or bad?
            if (g->players[i]!=NULL) {
                if (*(g->players[i]->inMap)!=computeMapDataSection(*(g->players[i]->absX),*(g->players[i]->absY))) {
                    if (*(g->players[i]->loggedIn))
                        addPlayerToMapTable(g,g->players[i]);
                    //fetchPlayersInMapSection(g,g->players[i]);
                }
                if (*(g->players[i]->loggedIn) && *(g->players[i]->inMap)>=0)
                    playerTick(g->players[i]);   //lava, water, healing
            }
        }
        npcsTick();                          //wandering NPCs
        combatTick();                        //fights, respawns, dropped items
        /*for (int i=0; i<*(g->nextNPCId); i++) { //process NPCs
             if (g->npcs[i]!=NULL) {
                 int sec = computeMapDataSection(npcX(g->npcs[i]),npcY(g->npcs[i]));
                 actionToPlayersInMapSection(g,sec,alertPlayerOfNpc,NULL,g->npcs[i]);
             }
        }*/
        pthread_mutex_unlock(&gameLock);
    }
}
