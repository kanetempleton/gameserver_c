#ifndef H_COMBAT
#define H_COMBAT
#include "../server.h"
/* Combat with NPCs, items on the ground and the Tour Guide's tutorial.
 * Runs with the game lock held. */
int handleCombatAction(Player* me, const char* action, char** words, int n);
void combatTick(void);                  /* from the game loop */
void sendGroundItems(Player* p);        /* items lying in your chunk (on entering it) */
int tutorial_talk(Player* p, Npc* npc); /* 1 if the Tour Guide handled the talk */
int npcInCombat(Npc* n);
#endif
