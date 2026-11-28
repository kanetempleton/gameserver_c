#include "Combat.h"
#include "Codes.h"
#include "SendMessage.h"
#include "BuildHandler.h"
#include "PlayerHandler.h"
#include "../../game/game.h"
#include "../../game/world/NpcLib.h"
#include "../../game/world/Items.h"
#include "../../util/text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

/* Combat with NPCs, items on the ground, and the Tour Guide's tutorial.
 *
 * Combat works like RuneScape's: the game runs in 0.6 second ticks, an
 * attack takes 4 ticks, and you have to be next to (or diagonal to) what
 * you're fighting. NPCs you attack fight back. Killed NPCs drop their item
 * and come back after their respawn time. Runs with the game lock held. */

#define TICK 0.6
#define ATTACK_TICKS 4
#define NPC_GIVE_UP 10.0          /* an NPC stops chasing a fight after this long */
#define GROUND_SECONDS 120.0      /* dropped items vanish after this */
#define MAX_GROUND 200
#define XP_PER_DAMAGE 4
#define XP_PER_KILL 10

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void sendf(Player* p, const char* fmt, ...) {
    static char buf[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    messageToClient(*(p->playerFd), buf);
}

static void result(Player* p, int ok, const char* kind, const char* msg) {
    sendf(p, BUILD_RESULT SPLIT "%d" SPLIT "%s" SPLIT "0" SPLIT "%s", ok, kind, msg);
}

static int secOf(int x, int y) { return computeMapDataSection(x, y); }
static int secOfPlayer(Player* p) { return secOf(*(p->absX), *(p->absY)); }

static int nextTo(int ax, int ay, int bx, int by) {
    return abs(ax - bx) <= 1 && abs(ay - by) <= 1;
}

/* sends to everyone logged in whose chunk is sec */
static void toChunk(int sec, const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player* o = mainGame->players[i];
        if (o != NULL && *(o->loggedIn) && secOfPlayer(o) == sec)
            messageToClient(*(o->playerFd), buf);
    }
}

static Player* playerById(int id) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player* o = mainGame->players[i];
        if (o != NULL && *(o->loggedIn) && *(o->playerId) == id)
            return o;
    }
    return NULL;
}

/* hit chance from accuracy against defence: 55% when even */
static int rollHit(int accuracy, int def) {
    int chance = 55 + 6 * (accuracy - def);
    if (chance < 10) chance = 10;
    if (chance > 95) chance = 95;
    return rand() % 100 < chance;
}

/* ---------------- items on the ground ---------------- */

typedef struct {
    int id, item, amount, x, y;
    double expires;
} Ground;

static Ground ground[MAX_GROUND];
static int nextGroundId = 1;

static void groundGone(int i) {
    toChunk(secOf(ground[i].x, ground[i].y), GROUND_GONE SPLIT "%d", ground[i].id);
    ground[i].id = 0;
}

static void dropItem(int item, int amount, int x, int y) {
    int slot = -1;
    for (int i = 0; i < MAX_GROUND && slot < 0; i++) {
        if (ground[i].id == 0)
            slot = i;
    }
    if (slot < 0) {                          /* full: the oldest goes */
        slot = 0;
        for (int i = 1; i < MAX_GROUND; i++) {
            if (ground[i].expires < ground[slot].expires)
                slot = i;
        }
        groundGone(slot);
    }
    Ground* g = &ground[slot];
    g->id = nextGroundId++;
    g->item = item;
    g->amount = amount;
    g->x = x;
    g->y = y;
    g->expires = now() + GROUND_SECONDS;
    toChunk(secOf(x, y), GROUND_ITEM SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d", g->id, item, amount, x, y);
}

void sendGroundItems(Player* p) {
    int sec = secOfPlayer(p);
    for (int i = 0; i < MAX_GROUND; i++) {
        Ground* g = &ground[i];
        if (g->id && secOf(g->x, g->y) == sec)
            sendf(p, GROUND_ITEM SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d", g->id, g->item, g->amount, g->x, g->y);
    }
}

/* 583: pick up an item next to you */
static void doPickUp(Player* me, char** w, int n) {
    if (n < 4)
        return;
    int id = atoi(w[3]);
    for (int i = 0; i < MAX_GROUND; i++) {
        Ground* g = &ground[i];
        if (g->id != id)
            continue;
        if (secOf(g->x, g->y) != secOfPlayer(me) || !nextTo(g->x, g->y, *(me->absX), *(me->absY))) {
            result(me, 0, "item", "You need to be next to it to pick it up.");
            return;
        }
        if (!inv_add(me, g->item, g->amount)) {
            result(me, 0, "item", "Your inventory is full.");
            return;
        }
        const ItemDef* d = item_get(g->item);
        char msg[64];
        snprintf(msg, sizeof(msg), "You pick up the %s.", d ? d->name : "item");
        sendInfoMessage(me, msg);
        groundGone(i);
        sendInventory(me);
        savePlayerInfo(me);
        return;
    }
}

/* ---------------- fighting ---------------- */

static void npcHitTo(Npc* n, int damage) {
    toChunk(secOf(npcX(n), npcY(n)), NPC_HIT SPLIT "%d" SPLIT "%d" SPLIT "%d" SPLIT "%d",
            n->spawnKey, damage, *(n->curHealth), *(n->maxHealth));
}

static void killNpc(Npc* n, Player* killer) {
    NpcDef* d = npcLib_get(*(n->npcID));
    int sec = secOf(npcX(n), npcY(n));
    n->dead = 1;
    n->respawnAt = now() + (d ? d->respawn : NPC_DEFAULT_RESPAWN);
    n->fightingPlayer = -1;
    toChunk(sec, NPC_GONE SPLIT "%d", n->spawnKey);
    if (d && d->drop > 0 && item_get(d->drop))
        dropItem(d->drop, 1, npcX(n), npcY(n));
    if (killer) {
        char msg[80];
        snprintf(msg, sizeof(msg), "You defeated the %s!", npcName(n));
        sendInfoMessage(killer, msg);
        killer->combatTarget = 0;
        gainXp(killer, XP_PER_KILL);
    }
    for (int i = 0; i < MAX_PLAYERS; i++) {   /* anyone else fighting it stops */
        Player* o = mainGame->players[i];
        if (o != NULL && o->combatTarget == n->spawnKey)
            o->combatTarget = 0;
    }
}

/* 582: attack an NPC (the client walks you next to it first) */
static void doAttack(Player* me, char** w, int n) {
    if (n < 4)
        return;
    Npc* npc = findNpcByKey(mainGame, atoi(w[3]), NULL);
    if (npc == NULL || npc->dead || secOf(npcX(npc), npcY(npc)) != secOfPlayer(me))
        return;
    if (!*(npc->options[1])) {
        result(me, 0, "combat", "You can't attack that.");
        return;
    }
    if (!nextTo(npcX(npc), npcY(npc), *(me->absX), *(me->absY))) {
        result(me, 0, "combat", "You need to be next to it to attack.");
        return;
    }
    me->combatTarget = npc->spawnKey;
    if (me->nextAttackAt < now())
        me->nextAttackAt = now();            /* swing on the next tick */
}

static void playerSwing(Player* p, Npc* npc, double t) {
    int maxHit = p->maxPower + playerBonus(p, 0);
    int accuracy = p->maxPower + playerBonus(p, 1);
    NpcDef* d = npcLib_get(*(npc->npcID));
    int def = d ? d->def : 0;
    int damage = rollHit(accuracy, def) ? rand() % (maxHit + 1) : 0;
    int sec = secOf(npcX(npc), npcY(npc));
    toChunk(sec, COMBAT_ANIM SPLIT "p" SPLIT "%d" SPLIT "%d", *(p->playerId), npc->spawnKey);
    if (damage > *(npc->curHealth))
        damage = *(npc->curHealth);
    *(npc->curHealth) -= damage;
    npcHitTo(npc, damage);
    p->nextAttackAt = t + ATTACK_TICKS * TICK;
    p->lastCombatAt = t;
    npc->lastCombatAt = t;
    if (npc->fightingPlayer < 0) {           /* it fights back, after a moment */
        npc->fightingPlayer = *(p->playerId);
        npc->nextAttackAt = t + 2 * TICK;
    }
    gainXp(p, damage * XP_PER_DAMAGE);
    if (*(npc->curHealth) <= 0)
        killNpc(npc, p);
}

static void npcSwing(Npc* npc, Player* p, double t) {
    NpcDef* d = npcLib_get(*(npc->npcID));
    int maxHit = d ? d->maxHit : 0;
    int accuracy = d ? d->level / 2 : 0;
    int damage = rollHit(accuracy, playerBonus(p, 2)) ? rand() % (maxHit + 1) : 0;
    toChunk(secOfPlayer(p), COMBAT_ANIM SPLIT "n" SPLIT "%d" SPLIT "%d", npc->spawnKey, *(p->playerId));
    npc->nextAttackAt = t + ATTACK_TICKS * TICK;
    npc->lastCombatAt = t;
    p->lastCombatAt = t;
    playerHurt(p, damage);
}

/* the game loop calls this 20 times a second; it acts once a tick */
void combatTick(void) {
    static double lastTick = 0;
    double t = now();
    if (t - lastTick < TICK)
        return;
    lastTick = t;

    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player* p = mainGame->players[i];
        if (p == NULL || !*(p->loggedIn) || p->combatTarget == 0)
            continue;
        Npc* npc = findNpcByKey(mainGame, p->combatTarget, NULL);
        if (npc == NULL || npc->dead || secOf(npcX(npc), npcY(npc)) != secOfPlayer(p)) {
            p->combatTarget = 0;
            continue;
        }
        if (nextTo(npcX(npc), npcY(npc), *(p->absX), *(p->absY)) && t >= p->nextAttackAt)
            playerSwing(p, npc, t);
    }

    for (int i = 0; i < *(mainGame->nextNPCId); i++) {
        Npc* npc = mainGame->npcs[i];
        if (npc == NULL)
            continue;
        if (npc->dead) {
            if (t >= npc->respawnAt) {       /* back, at full health, where it was placed */
                npc->dead = 0;
                *(npc->curHealth) = *(npc->maxHealth);
                setNPCCoords(npc, npc->homeX, npc->homeY, npcZ(npc));
                announceNpc(npc);
            }
            continue;
        }
        if (npc->fightingPlayer < 0)
            continue;
        Player* p = playerById(npc->fightingPlayer);
        if (p == NULL || secOfPlayer(p) != secOf(npcX(npc), npcY(npc)) || t - npc->lastCombatAt > NPC_GIVE_UP) {
            npc->fightingPlayer = -1;        /* they left, or it's been quiet a while */
            continue;
        }
        if (nextTo(npcX(npc), npcY(npc), *(p->absX), *(p->absY)) && t >= npc->nextAttackAt)
            npcSwing(npc, p, t);
    }

    for (int i = 0; i < MAX_GROUND; i++) {
        if (ground[i].id && t >= ground[i].expires)
            groundGone(i);
    }
}

int npcInCombat(Npc* n) {
    return n->fightingPlayer >= 0 || now() - n->lastCombatAt < 5.0;
}

/* ---------------- the Tour Guide's tutorial ---------------- */

/* Scripted conversations use reply targets "a<N>": the client sends
 * DIALOGUE_ACTION and the server answers with the next conversation. */

#define TOUR_GUIDE_TYPE 0
enum { TUT_NONE = 0, TUT_STARTED = 1, TUT_DONE = 2 };

static void say(Player* p, Npc* npc, const char* dialogue) {
    sendf(p, NPC_DIALOGUE SPLIT "%d" SPLIT "%s", npc->spawnKey, dialogue);
}

static void sayStored(Player* p, Npc* npc) {
    char d[DIALOGUE_MAX_LEN + 1];
    if (!npc->hasDialogue || dialogue_load(npc->spawnKey, d, sizeof(d)) != 0)
        snprintf(d, sizeof(d), "Welcome! Everything you see here was built by players like you.");
    say(p, npc, d);
}

static const char* BUILDING_PAGES =
    "Open the wrench tab at the top right and click Open Map Editor. On a blank chunk you can paint any tile from the list.|"
    "Create Tile draws your own tile in pixel art. Tiles can be solid, slow to walk through, or even hurt - like lava!|"
    "Open NPC Editor to place characters like me. Create NPC draws one, and you can write what it says.";

static void setQuest(Player* p, int state) {
    p->quest[QUEST_TUTORIAL] = state;
    sendQuest(p, QUEST_TUTORIAL);
    savePlayerInfo(p);
}

/* called when someone talks to an NPC; returns 1 if it handled the talk */
int tutorial_talk(Player* p, Npc* npc) {
    if (*(npc->npcID) != TOUR_GUIDE_TYPE)
        return 0;
    int state = p->quest[QUEST_TUTORIAL];
    char d[1200];
    if (state == TUT_NONE) {
        say(p, npc, "Hi! I'm the Tour Guide. Everything here was built by players like you. Fancy a tutorial?"
                    "^Yes please, teach me!~a1^Just tell me about this place.~a9^Bye!~0");
    } else if (state == TUT_STARTED && inv_count(p, ITEM_RACCOON_TAIL) > 0) {
        say(p, npc, "Is that a raccoon tail? Great work! Hand it over and I'll stitch you something special."
                    "^Here you go.~a4^Not yet.~0");
    } else if (state == TUT_STARTED) {
        snprintf(d, sizeof(d), "Have you dealt with that raccoon yet? It's in the chunk just south of here. "
                               "Wield your sword first: click it in your inventory."
                               "^Explain building again?~a2%s^I'm on it!~0",
                 owns(p, ITEM_SWORD) ? "" : "^I lost my sword.~a3");
        say(p, npc, d);
    } else {
        sayStored(p, npc);
    }
    return 1;
}

/* 585: the player picked a scripted reply */
static void doDialogueAction(Player* p, char** w, int n) {
    if (n < 5)
        return;
    Npc* npc = findNpcByKey(mainGame, atoi(w[3]), NULL);
    int action = atoi(w[4]);
    if (npc == NULL || npc->dead || *(npc->npcID) != TOUR_GUIDE_TYPE || secOf(npcX(npc), npcY(npc)) != secOfPlayer(p)
        || !nextTo(npcX(npc), npcY(npc), *(p->absX), *(p->absY)))
        return;
    int state = p->quest[QUEST_TUTORIAL];
    char d[1400];
    switch (action) {
        case 1:                              /* start the tutorial */
            if (state != TUT_NONE)
                return;
            if (!owns(p, ITEM_SWORD) && !inv_add(p, ITEM_SWORD, 1)) {
                say(p, npc, "I have a sword for you, but your inventory is full. Make some room and talk to me again.");
                return;
            }
            sendInventory(p);
            setQuest(p, TUT_STARTED);
            sendInfoMessage(p, "The Tour Guide gives you a sword.");
            snprintf(d, sizeof(d), "Of course! First, building.|%s|"
                     "Now for some adventure. I've put a sword in your inventory. Click it in the inventory tab (the sack) to wield it.|"
                     "There's a raccoon in the chunk just south of here. Defeat it and bring me its tail!^I'm on it!~0",
                     BUILDING_PAGES);
            say(p, npc, d);
            break;
        case 2:                              /* building again */
            snprintf(d, sizeof(d), "%s^Thanks!~0", BUILDING_PAGES);
            say(p, npc, d);
            break;
        case 3:                              /* lost the sword */
            if (state != TUT_STARTED || owns(p, ITEM_SWORD))
                return;
            if (!inv_add(p, ITEM_SWORD, 1)) {
                say(p, npc, "Your inventory is full. Make some room and I'll give you another.");
                return;
            }
            sendInventory(p);
            savePlayerInfo(p);
            say(p, npc, "Here's another sword. Try not to lose this one!");
            break;
        case 4:                              /* hand over the tail */
            if (state != TUT_STARTED || !inv_take(p, ITEM_RACCOON_TAIL))
                return;
            inv_add(p, ITEM_RACCOON_HAT, 1);   /* the tail's slot is free now */
            sendInventory(p);
            setQuest(p, TUT_DONE);
            sendInfoMessage(p, "The Tour Guide turns the tail into a Raccoon Tail Hat.");
            sendInfoMessage(p, "Quest complete: Tutorial!");
            result(p, 1, "quest", "Quest complete: Tutorial!");
            gainXp(p, 20);
            say(p, npc, "There you go - a Raccoon Tail Hat! Click it in your inventory to wear it. "
                        "That's the tutorial done. Have fun building!");
            break;
        case 9:
            sayStored(p, npc);
            break;
    }
}

int handleCombatAction(Player* me, const char* action, char** w, int n) {
    if (strcmp(action, ATTACK_NPC) == 0) doAttack(me, w, n);
    else if (strcmp(action, PICK_UP) == 0) doPickUp(me, w, n);
    else if (strcmp(action, DIALOGUE_ACTION) == 0) doDialogueAction(me, w, n);
    else
        return 0;
    return 1;
}
