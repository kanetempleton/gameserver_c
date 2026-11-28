#include "PlayerHandler.h"
#include "Codes.h"
#include "SendMessage.h"
#include "BuildHandler.h"
#include "../../game/game.h"
#include "../../game/login/Database.h"
#include "../../game/world/Chunks.h"
#include "../../game/world/Messages.h"
#include "../../game/world/TileLib.h"
#include "../../game/map/MapData.h"
#include "../../util/text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

/* must match the client's avatar parts (gfx/ui/AvatarParts.h) */
#define LOOK_LEN 9
#define LOOK_GENDERS 2
#define LOOK_HAIRS 9
#define LOOK_SHIRTS 4
#define LOOK_LEGS 3
#define LOOK_SKINS 6

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void sendf(Player* p, const char* fmt, ...) {
    static char buf[8192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    messageToClient(*(p->playerFd), buf);
}

static void result(Player* p, int ok, const char* kind, const char* msg) {
    sendf(p, BUILD_RESULT SPLIT "%d" SPLIT "%s" SPLIT "0" SPLIT "%s", ok, kind, msg);
}

static int lookValue(char c) {
    const char* a = ART_ALPHABET;
    const char* hit = strchr(a, c);
    return (hit == NULL || c == '\0') ? -1 : (int)(hit - a);
}

int validLook(const char* look) {
    if (strlen(look) != LOOK_LEN)
        return 0;
    int v[LOOK_LEN];
    for (int i = 0; i < LOOK_LEN; i++) {
        v[i] = lookValue(look[i]);
        if (v[i] < 0)
            return 0;
    }
    if (v[0] >= LOOK_GENDERS || v[1] >= LOOK_HAIRS || v[2] >= LOOK_SHIRTS || v[3] >= LOOK_LEGS || v[4] >= LOOK_SKINS)
        return 0;
    for (int i = 5; i < LOOK_LEN; i++) {
        if (v[i] < 1 || v[i] > 63)
            return 0;
    }
    return 1;
}

static Player* onlinePlayer(const char* name) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player* p = mainGame->players[i];
        if (p != NULL && *(p->loggedIn) && strcmp(p->playerName, name) == 0)
            return p;
    }
    return NULL;
}

static void sendInventory(Player* p) {
    char buf[1024];
    int len = 0;
    buf[0] = '\0';
    for (int i = 0; i < INVENTORY_SIZE; i++) {
        if (p->inv[i][0] > 0 && p->inv[i][1] > 0)
            len += snprintf(buf + len, sizeof(buf) - len, "%s%d,%d,%d", len ? "|" : "", i, p->inv[i][0], p->inv[i][1]);
    }
    sendf(p, INVENTORY SPLIT "%s", len ? buf : "-");
}

void sendStats(Player* p) {
    sendf(p, MY_STATS SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d",
          p->level, p->hp, p->maxHp, p->power, p->maxPower, p->cardio, p->maxCardio);
}

/* ---------------- health, damage and swimming ---------------- */

#define STEP_SECS 0.14          /* fastest walking: one tile per this many seconds */
#define STEP_SLACK 0.5          /* lets steps bunch up a little (network jitter) */
#define BREATH_TICKS 2          /* in water, lose 1 Cardio every 2 seconds */
#define REGEN_TICKS 10          /* out of danger, heal 1 hitpoint every 10 seconds */

/* Walking speed. The tile you're standing on decides how fast you can
 * leave it: slowness N takes N+1 times as long. Average speed is limited,
 * short bursts are ok. */
int playerMayStep(Player* p) {
    TileDef* t = tileLib_get(getTileAt(*(p->absX), *(p->absY)));
    int slow = t ? t->slow : 0;
    double interval = STEP_SECS * (1 + slow);
    double t0 = now();
    double clock = p->moveClock < t0 - STEP_SLACK ? t0 - STEP_SLACK : p->moveClock;
    clock += interval;
    if (clock > t0 + STEP_SLACK)
        return 0;
    p->moveClock = clock;
    return 1;
}

static void healthTo(Player* p, int id, int damage, int hp, int maxHp) {
    sendf(p, PLAYER_HIT SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d", id, damage, hp, maxHp);
}

/* tells everyone in the chunk (you included) about a hit or a health change */
static void broadcastHealth(Player* p, int damage) {
    int sec = computeMapDataSection(*(p->absX), *(p->absY));
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player* o = mainGame->players[i];
        if (o != NULL && *(o->loggedIn) && computeMapDataSection(*(o->absX), *(o->absY)) == sec)
            healthTo(o, *(p->playerId), damage, p->hp, p->maxHp);
    }
}

static void die(Player* p) {
    sendf(p, YOU_DIED SPLIT "1");
    sendInfoMessage(p, "You died.");
    p->hp = p->maxHp;
    p->cardio = p->maxCardio;
    p->breathTicks = p->regenTicks = 0;
    p->moveClock = 0;
    /* back to the spawn point, or the safe tile nearest it if someone
     * has built lava or water there */
    int bx = (START_X / MAP_WIDTH) * MAP_WIDTH, by = (START_Y / MAP_HEIGHT) * MAP_HEIGHT;
    int sx = START_X, sy = START_Y, bestD = -1;
    for (int y = by; y < by + MAP_HEIGHT; y++) {
        for (int x = bx; x < bx + MAP_WIDTH; x++) {
            int d = (x - START_X) * (x - START_X) + (y - START_Y) * (y - START_Y);
            if (tileLib_safe(getTileAt(x, y)) && (bestD < 0 || d < bestD)) {
                bestD = d;
                sx = x;
                sy = y;
            }
        }
    }
    movePlayerTo(p, sx, sy);
    sendStats(p);
    broadcastHealth(p, 0);
    savePlayerInfo(p);
}

/* Once a second: the tile you're standing on can hurt you (lava), and
 * water uses up your breath (Cardio), then drowns you. */
void playerTick(Player* p) {
    double t = now();
    if (t - p->envClock < 1.0)
        return;
    p->envClock = p->envClock == 0 || t - p->envClock > 3 ? t : p->envClock + 1.0;
    TileDef* tile = tileLib_get(getTileAt(*(p->absX), *(p->absY)));
    int damage = 0, statsChanged = 0;
    if (tile && tile->swim) {
        if (p->cardio > 0) {
            if (++p->breathTicks >= BREATH_TICKS) {
                p->breathTicks = 0;
                p->cardio--;
                statsChanged = 1;
            }
        } else {
            damage += 1;                      /* out of breath: drowning */
        }
    } else {
        p->breathTicks = 0;
        if (p->cardio < p->maxCardio) {       /* catch your breath */
            p->cardio++;
            statsChanged = 1;
        }
    }
    if (tile && tile->dps > 0)
        damage += tile->dps;
    if (damage > 0) {
        p->hp -= damage;
        if (p->hp < 0)
            p->hp = 0;
        p->lastHurtAt = t;
        p->regenTicks = 0;
        broadcastHealth(p, damage);
        sendStats(p);
        if (p->hp == 0)
            die(p);
        return;
    }
    if (p->hp < p->maxHp && ++p->regenTicks >= REGEN_TICKS) {
        p->regenTicks = 0;
        p->hp++;
        broadcastHealth(p, 0);
        statsChanged = 1;
    }
    if (statsChanged)
        sendStats(p);
}

void sendPlayerSetup(Player* p) {
    sendf(p, ACCOUNT_INFO SPLIT "%s" SPLIT "%ld", p->playerName, p->created); /* first: the client starts fresh on it */
    sendf(p, MY_LOOK SPLIT "%s" SPLIT "%d", p->look, p->hasLook);
    sendInventory(p);
    sendStats(p);
    char list[3600];
    pm_list(p->playerName, list, sizeof(list));
    sendf(p, PM_LIST SPLIT "%s", list[0] ? list : "-");
}

static void doSetLook(Player* me, char** w, int n) {
    if (n < 4 || !validLook(w[3]))
        return;
    snprintf(me->look, sizeof(me->look), "%s", w[3]);
    me->hasLook = 1;
    savePlayerInfo(me);
    sendf(me, MY_LOOK SPLIT "%s" SPLIT "1", me->look);
    /* everyone in the chunk sees the new look */
    int sec = computeMapDataSection(*(me->absX), *(me->absY));
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player* o = mainGame->players[i];
        if (o != NULL && o != me && *(o->loggedIn) && computeMapDataSection(*(o->absX), *(o->absY)) == sec)
            sendPlayerPresenceTo(me, o, *(me->absX), *(me->absY));
    }
}

/* 567 center ; sec,data|sec,data ... for the 3x3 chunks around the player */
static void doMinimap(Player* me) {
    int cx = *(me->absX) / MAP_WIDTH, cy = *(me->absY) / MAP_HEIGHT;
    char buf[6000];
    int len = 0;
    buf[0] = '\0';
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (cx + dx < 0 || cy + dy < 0)
                continue;
            int sec = chunk_sectionAt(cx + dx, cy + dy);
            if (!chunk_hasData(sec))
                continue;
            char data[CHUNK_DATA_LEN + 1];
            chunk_mapString(sec, data);
            len += snprintf(buf + len, sizeof(buf) - len, "%s%d,%s", len ? "|" : "", sec, data);
        }
    }
    sendf(me, MINIMAP SPLIT "%d" SPLIT "%s", chunk_sectionAt(cx, cy), len ? buf : "-");
}

static void doCheckPlayer(Player* me, char** w, int n) {
    if (n < 4)
        return;
    int exists = accountExists(w[3]) && strcmp(w[3], me->playerName) != 0;
    sendf(me, PLAYER_EXISTS SPLIT "%s" SPLIT "%d", validUsername(w[3]) ? w[3] : "?", exists);
}

static void doSendPm(Player* me, char** w, int n) {
    if (n < 5)
        return;
    const char* to = w[3];
    const char* text = w[4];
    if (!accountExists(to) || strcmp(to, me->playerName) == 0) {
        result(me, 0, "pm", "That player does not exist.");
        return;
    }
    if (!validFreeText(text, PM_MAX_LEN)) {
        result(me, 0, "pm", "Messages are 1-120 characters.");
        return;
    }
    double t = now();
    if (t - me->lastMessageAt < 0.6) {
        result(me, 0, "pm", "Slow down a little.");
        return;
    }
    me->lastMessageAt = t;
    long when = (long)time(NULL);
    if (pm_store(me->playerName, to, text, when) != 0) {
        result(me, 0, "pm", "The server couldn't save that message.");
        return;
    }
    sendf(me, PM_NEW SPLIT "%s" SPLIT "%s" SPLIT "%ld" SPLIT "%s", me->playerName, to, when, text);
    Player* other = onlinePlayer(to);
    if (other != NULL)
        sendf(other, PM_NEW SPLIT "%s" SPLIT "%s" SPLIT "%ld" SPLIT "%s", me->playerName, to, when, text);
}

static void doOpenConvo(Player* me, char** w, int n) {
    if (n < 4 || !validUsername(w[3]))
        return;
    char hist[3800];
    pm_history(me->playerName, w[3], hist, sizeof(hist));
    sendf(me, PM_HISTORY SPLIT "%s" SPLIT "%s", w[3], hist[0] ? hist : "-");
}

static void doChangePassword(Player* me, char** w, int n) {
    if (n < 5)
        return;
    int r = changePassword(me->playerName, w[3], w[4]);
    if (r == 0)
        result(me, 1, "password", "Password changed.");
    else if (r == -2)
        result(me, 0, "password", "New passwords are 1-20 lowercase letters or numbers.");
    else
        result(me, 0, "password", "Your current password is wrong.");
}

int handlePlayerAction(Player* me, const char* action, char** w, int n) {
    if (strcmp(action, SET_LOOK) == 0) doSetLook(me, w, n);
    else if (strcmp(action, GET_MINIMAP) == 0) doMinimap(me);
    else if (strcmp(action, CHECK_PLAYER) == 0) doCheckPlayer(me, w, n);
    else if (strcmp(action, SEND_PM) == 0) doSendPm(me, w, n);
    else if (strcmp(action, OPEN_CONVO) == 0) doOpenConvo(me, w, n);
    else if (strcmp(action, CHANGE_PASSWORD) == 0) doChangePassword(me, w, n);
    else
        return 0;
    return 1;
}
