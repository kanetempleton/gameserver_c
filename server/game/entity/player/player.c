#include "player.h"
#include "../../world/Items.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include "../../game.h"
#include "../../../net/server.h"
#include "../../../net/communication/Codes.h"
#include "../../../net/communication/SendMessage.h"

Player * newPlayer() {
    return (Player*)calloc(1, sizeof(Player));   /* every field starts at 0 */
}
void initPlayer(Player * p, char* name, int fd, int id) {
    p->playerId = malloc(sizeof(int));
    p->playerFd = malloc(sizeof(int));
    p->absX = malloc(sizeof(int));
    p->absY = malloc(sizeof(int));
    p->lastX = malloc(sizeof(int));
    p->lastY = malloc(sizeof(int));
    p->playerName = malloc(sizeof(char)*13); //12 characters + terminator
    p->inMap = malloc(sizeof(int));
    p->loggedIn = malloc(sizeof(int));
    *(p->playerId) = id;
    *(p->playerFd) = fd;
    *(p->absX) = -1;
    *(p->absY) = -1;
    *(p->lastX) = -1;
    *(p->lastY) = -1;
    *(p->loggedIn) = 1;
    *(p->inMap) = -1;
    snprintf(p->playerName,13,"%s",name);
    p->lastCreateAt = p->lastSaveAt = p->lastSpawnAt = -1000;
    p->lastWorldMapAt = p->lastTravelAt = p->lastMessageAt = p->lastEditAt = -1000;
    snprintf(p->look, sizeof(p->look), "%s", DEFAULT_LOOK);
    p->hasLook = 0;
    p->created = 0;
    p->level = 1;
    p->hp = p->maxHp = 10;
    p->power = p->maxPower = 1;
    p->cardio = p->maxCardio = 10;
    p->moveClock = p->envClock = p->lastHurtAt = 0;
    memset(p->equip, 0, sizeof(p->equip));
    memset(p->quest, 0, sizeof(p->quest));
    p->xp = p->skillPoints = 0;
    p->combatTarget = 0;
    p->nextAttackAt = p->lastCombatAt = 0;
    p->breathTicks = p->regenTicks = 0;
    memset(p->inv, 0, sizeof(p->inv));
    p->starterGiven = 0;
    /*for (int i=0; i<strlen(name); i++) {
        *(p->playerName+i)=name[i];
    }*/
}
void deletePlayer(Player * p) {
    free(p->playerId);
    free(p->playerFd);
    free(p->absX);
    free(p->absY);
    free(p->lastX);
    free(p->lastY);
    free(p->inMap);
    free(p->playerName);
    free(p->loggedIn);
    free(p); //the struct itself (callers must not use p afterwards)
}

void setPlayerToNew(Player * p) { //initialize fields to what they should be for new players
    *(p->absX)=START_X;
    *(p->absY)=START_Y;
    p->created = (long)time(NULL);
}

/* data/player/<name>.txt
 *   <x> <y>
 *   look <code>
 *   created <unix time>
 *   stats <level> <hp> <maxhp> <power> <maxpower> <cardio> <maxcardio>
 *   starter 1
 *   inv <slot> <item> <amount>      (one line per filled slot)
 *   equip <slot> <item>             (one line per worn item)
 *   xp <xp> <skill points>
 *   quest <id> <state>
 *   EOF
 * Older files only have the first line; the rest get defaults. */
void savePlayerInfo(Player * p) {
    char path[64], tmp[72];
    snprintf(path, sizeof(path), "data/player/%s.txt", p->playerName);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE * fp = fopen(tmp, "w");
    if (fp == NULL) {
        perror("savePlayerInfo");
        return;
    }
    fprintf(fp, "%d %d \n", *(p->absX), *(p->absY));
    if (p->hasLook)
        fprintf(fp, "look %s\n", p->look);
    if (p->created)
        fprintf(fp, "created %ld\n", p->created);
    fprintf(fp, "stats %d %d %d %d %d %d %d\n", p->level, p->hp, p->maxHp, p->power, p->maxPower,
            p->cardio, p->maxCardio);
    if (p->starterGiven)
        fprintf(fp, "starter 1\n");
    for (int i = 0; i < INVENTORY_SIZE; i++) {
        if (p->inv[i][0] > 0 && p->inv[i][1] > 0)
            fprintf(fp, "inv %d %d %d\n", i, p->inv[i][0], p->inv[i][1]);
    }
    for (int i = 0; i < EQUIPMENT_SLOTS; i++) {
        if (p->equip[i] > 0)
            fprintf(fp, "equip %d %d\n", i, p->equip[i]);
    }
    fprintf(fp, "xp %d %d\n", p->xp, p->skillPoints);
    for (int i = 0; i < NUM_QUESTS; i++) {
        if (p->quest[i])
            fprintf(fp, "quest %d %d\n", i, p->quest[i]);
    }
    fprintf(fp, "EOF");
    fclose(fp);
    rename(tmp, path);
}

void loadPlayerInfo(Player * p) { //called on login
    char path[64];
    snprintf(path, sizeof(path), "data/player/%s.txt", p->playerName);
    FILE *fp = fopen(path, "r");
    if (fp == NULL) { //new player
        printf("file not found make it\n");
        setPlayerToNew(p);
    } else {
        char line[256];
        int lineNum = 0;
        while (fgets(line, sizeof(line), fp)) {
            int a, b, c, d, e, f, g;
            char word[32];
            if (lineNum++ == 0 && sscanf(line, "%d %d", &a, &b) == 2) {
                *(p->absX) = a;
                *(p->absY) = b;
            } else if (sscanf(line, "look %11s", word) == 1) {
                snprintf(p->look, sizeof(p->look), "%.11s", word);
                p->hasLook = 1;
            } else if (sscanf(line, "created %d", &a) == 1) {
                p->created = a;
            } else if (sscanf(line, "stats %d %d %d %d %d", &a, &b, &c, &d, &e) == 5) {
                p->level = a; p->hp = b; p->maxHp = c; p->power = d; p->maxPower = e;
                if (sscanf(line, "stats %d %d %d %d %d %d %d", &a, &b, &c, &d, &e, &f, &g) == 7) {
                    p->cardio = f;
                    p->maxCardio = g;
                }
            } else if (sscanf(line, "starter %d", &a) == 1) {
                p->starterGiven = a;
            } else if (sscanf(line, "inv %d %d %d", &a, &b, &c) == 3 && a >= 0 && a < INVENTORY_SIZE) {
                p->inv[a][0] = b;
                p->inv[a][1] = c;
            } else if (sscanf(line, "equip %d %d", &a, &b) == 2 && a >= 0 && a < EQUIPMENT_SLOTS) {
                p->equip[a] = b;
            } else if (sscanf(line, "xp %d %d", &a, &b) == 2) {
                p->xp = a < 0 ? 0 : a;
                p->skillPoints = b < 0 ? 0 : b;
            } else if (sscanf(line, "quest %d %d", &a, &b) == 2 && a >= 0 && a < NUM_QUESTS) {
                p->quest[a] = b;
            }
        }
        fclose(fp);
    }
    if (p->maxHp < 1) p->maxHp = 10;
    if (p->hp < 1 || p->hp > p->maxHp) p->hp = p->maxHp;      /* never log in dead */
    if (p->maxCardio < 1) p->maxCardio = 10;
    if (p->cardio < 0 || p->cardio > p->maxCardio) p->cardio = p->maxCardio;
    if (!p->starterGiven) {          /* everyone starts with $25 */
        int slot = -1;
        for (int i = 0; i < INVENTORY_SIZE && slot < 0; i++)
            if (p->inv[i][0] == ITEM_DOLLAR) slot = i;
        for (int i = 0; i < INVENTORY_SIZE && slot < 0; i++)
            if (p->inv[i][0] <= 0 || p->inv[i][1] <= 0) slot = i;
        if (slot >= 0) {
            if (p->inv[slot][0] != ITEM_DOLLAR)
                p->inv[slot][1] = 0;
            p->inv[slot][0] = ITEM_DOLLAR;
            p->inv[slot][1] += 25;
        }
        p->starterGiven = 1;
    }
    savePlayerInfo(p);
}

void setPlayerCoords(Player * p, int x, int y) {
    *(p->absX) = x;
    *(p->absY) = y;
    savePlayerInfo(p);
}
