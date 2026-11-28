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
    char name[NPC_NAME_MAX + 1];
    char creator[13];
} NpcDef;

void npcLib_init(void);
int npcLib_count(void);
NpcDef* npcLib_at(int index);
NpcDef* npcLib_get(int id);
int npcLib_create(const char* name, int level, int hp, int talk, int attack,
                  const char* art, const char* creator, char* err, int errLen);
int npcLib_loadArt(int id, char* out);   /* ART_LEN+1 bytes; 0 on success */

int dialogue_valid(const char* d, char* err, int errLen);
int dialogue_save(int spawnKey, const char* d);
int dialogue_load(int spawnKey, char* out, int cap);   /* 0 on success */
void dialogue_delete(int spawnKey);
#endif
