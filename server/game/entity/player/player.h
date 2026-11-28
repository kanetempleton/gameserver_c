#ifndef PLAYER_H
#define PLAYER_H

#define INVENTORY_SIZE 40
#define EQUIPMENT_SLOTS 7          /* head, torso, legs, feet, hands, weapon, shield */
#define QUEST_TUTORIAL 0
#define NUM_QUESTS 1
#define DEFAULT_LOOK "00000kuL4"

typedef struct {
    int * playerId;
    int * playerFd;
    char * playerName;
    int * absX;
    int * absY;
    int * lastX;
    int * lastY;
    int * inMap;
    int * loggedIn;
    /* flood protection for the builder actions (seconds, monotonic clock) */
    double lastCreateAt;
    double lastSaveAt;
    double lastSpawnAt;
    double lastWorldMapAt;
    double lastTravelAt;
    double lastMessageAt;
    double lastEditAt;
    /* character, stats and items (saved in data/player/<name>.txt) */
    char look[12];         /* appearance code, see Avatar in the client */
    int hasLook;           /* 0 until the player has made their character */
    long created;          /* account creation time (0 = before this was recorded) */
    int level, hp, maxHp, power, maxPower;
    int cardio, maxCardio;         /* breath: used up swimming, then you drown */
    double moveClock;              /* walking speed limit (see playerMayStep) */
    double envClock;               /* last once-a-second check of the tile you're on */
    double lastHurtAt;
    int breathTicks, regenTicks;
    int inv[INVENTORY_SIZE][2];    /* item id, amount (0 = empty) */
    int starterGiven;
    int equip[EQUIPMENT_SLOTS];    /* item id worn in each slot (0 = nothing) */
    int xp, skillPoints;           /* skill points: one per level, spent on Power or Health */
    int quest[NUM_QUESTS];         /* 0 not started, then each quest's own steps */
    /* combat (not saved) */
    int combatTarget;              /* spawn key of the NPC you're attacking, or 0 */
    double nextAttackAt;
    double lastCombatAt;
} Player;
Player * newPlayer();
void initPlayer(Player * p, char* name, int fd, int id);
void deletePlayer(Player * p);
void setPlayerCoords(Player * p, int x, int y);
void savePlayerInfo(Player * p);
void loadPlayerInfo(Player * p);
void setPlayerToNew(Player * p);
#endif
