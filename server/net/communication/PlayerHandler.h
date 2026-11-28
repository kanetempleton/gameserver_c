#ifndef H_PLAYERHANDLER
#define H_PLAYERHANDLER
#include "../server.h"
/* Character looks, inventory/stats, private messages, minimap and account
 * settings. Runs with the game lock held. */
int handlePlayerAction(Player* me, const char* action, char** words, int n);
void sendPlayerSetup(Player* p);          /* everything a client needs after login */
int validLook(const char* look);
void sendStats(Player* p);
void playerTick(Player* p);               /* once a second: lava, water and healing */
int playerMayStep(Player* p);             /* walking speed limit */
#endif
