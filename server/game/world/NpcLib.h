#ifndef H_NPCLIB
#define H_NPCLIB
/* NPC types ("the NPC library") and dialogue.
 *
 *  data/npc/npcdata.txt         one line per NPC type (see the file header)
 *  data/npc/art/<id>.txt        32x32 pixel art for player-made NPC types
 *  data/npc/spawn.txt           NPCs placed in the world
 *  data/npc/dialogue/<key>.txt  what a placed NPC says
 *
 * Dialogue format (one line, max DIALOGUE_MAX_LEN bytes):
 *   pages separated by '|', each page:  npc text ^ reply~target ^ reply~target ...
 *   target: n = next page, 0 = end the conversation, 1..8 = that page.
 *   A page with no replies shows "Continue". */

#define NPC_NAME_MAX 24
#define NPC_FIRST_CUSTOM 100
#define NPC_MAX_TYPES 2000
#define NPC_MAX_LEVEL 999
#define NPC_MAX_HP 100000
#define NPC_MAX_WANDER 6
#define NPC_MAX_CROSS 9
#define NPC_OPTION_TALK 0
#define NPC_OPTION_ATTACK 1

#define DIALOGUE_MAX_PAGES 8
#define DIALOGUE_MAX_REPLIES 3
#define DIALOGUE_TEXT_MAX 120
#define DIALOGUE_REPLY_MAX 40
#define DIALOGUE_MAX_LEN 2200

typedef struct {
    int id;
    int level;
    int hp;
    int options[2];
    int hasArt;
    int wander;            /* 0: stays put. N: walks around within N tiles of where it was placed */
    int cross;             /* the slowest tiles it can walk on: 0 = normal ground only,
                              1 = also slowness-1 tiles (e.g. water)... Solid tiles never. */
    int maxHit;            /* combat: most damage it can do in one hit */
    int def;               /* combat: makes it harder to hit */
    int respawn;           /* seconds until it comes back after being killed */
    int drop;              /* item it leaves when killed (0 = nothing) */
    char name[NPC_NAME_MAX + 1];
    char creator[13];
} NpcDef;

void npcLib_init(void);
int npcLib_count(void);
NpcDef* npcLib_at(int index);
NpcDef* npcLib_get(int id);
int npcLib_create(const char* name, int level, int hp, int talk, int attack,
                  const char* art, const char* creator, char* err, int errLen);
/* Changes an NPC type; art may be NULL to keep the picture. 0 on success. */
int npcLib_update(int id, const char* name, int level, int hp, int talk, int attack,
                  const char* art, char* err, int errLen);
void npcLib_setMovement(int id, int wander, int cross);  /* clamps; saves */
void npcLib_setCombat(int id, int maxHit, int def, int respawn);  /* clamps; saves */
#define NPC_MAX_HIT 99
#define NPC_MAX_DEF 99
#define NPC_DEFAULT_RESPAWN 60
#define NPC_MAX_RESPAWN 3600
int npcLib_loadArt(int id, char* out);   /* ART_LEN+1 bytes; 0 on success */

int dialogue_valid(const char* d, char* err, int errLen);
int dialogue_save(int spawnKey, const char* d);
int dialogue_load(int spawnKey, char* out, int cap);   /* 0 on success */
void dialogue_delete(int spawnKey);
#endif
