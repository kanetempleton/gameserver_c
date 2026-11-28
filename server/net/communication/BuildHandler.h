#ifndef H_BUILDHANDLER
#define H_BUILDHANDLER
#include "../server.h"

/* Builder protocol (codes 54x client->server, 53x/56x server->client).
 * Full list in Codes.h. Everything here runs with the game lock held. */

int playerIsAdmin(const char* name);

/* Returns 1 if the action was a builder action (handled or refused). */
int handleBuildAction(Player* me, const char* action, char** words, int n);

/* Sent when a player loads a chunk: who may edit it and the NPCs in it. */
void sendChunkStatus(Player* p);
void sendNpcsInSection(Player* p);
void movePlayerTo(Player* me, int x, int y);   /* teleport (travel, respawn) */
void npcsTick(void);
void announceNpc(Npc* n);                      /* tell its chunk where it is */                           /* wandering NPCs (game loop) */
void sendLoginNotice(Player* p);
#endif
