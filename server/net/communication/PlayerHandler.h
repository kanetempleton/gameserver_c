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
void sendInventory(Player* p);
void sendEquipment(Player* p);
void sendXp(Player* p);
void sendQuest(Player* p, int quest);
int inv_add(Player* p, int item, int amount);   /* 0 if the inventory is full */
int inv_count(Player* p, int item);
int inv_take(Player* p, int item);              /* removes one; 0 if none */
int owns(Player* p, int item);                  /* in the inventory or worn */
void broadcastLook(Player* me);
void broadcastHealth(Player* p, int damage);    /* damage -1 = a miss */
int playerBonus(Player* p, int which);          /* equipment: 0 damage, 1 accuracy, 2 def */
void gainXp(Player* p, int amount);
void playerHurt(Player* p, int damage);         /* 0 = a miss */
#endif
