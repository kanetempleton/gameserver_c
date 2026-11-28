#include "NPC.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../../world/NpcLib.h"

/*typedef struct {
    Entity* entity;
    int* npcID;
    int* curHealth;
    int* maxHealth;
} NPC;
*/

Npc* newNPC() {
    return (Npc*)calloc(1, sizeof(Npc));
}
void initNPC(Npc* n, int id, int x, int y,int z, int hp, char* name) {
    n->entity = newEntity();
    initEntity(n->entity,0,0,0);
    setEntityCoordinates(n->entity,x,y,z);
    setEntityName(n->entity,name);
    n->curHealth = malloc(sizeof(int));
    n->maxHealth = malloc(sizeof(int));
    n->serverID = malloc(sizeof(int));
    n->npcID = malloc(sizeof(int));
    n->powerLevel = malloc(sizeof(int));
    for (int i=0; i<NUM_NPC_CLICK_OPTIONS; i++) {
        n->options[i]=malloc(sizeof(int));
        *(n->options[i])=0;
    }
    *(n->powerLevel)=1;
    *(n->curHealth)=hp;
    *(n->maxHealth)=hp;
    *(n->npcID) = id;
    *(n->serverID) = -1;
    n->spawnKey = -1;
    strcpy(n->spawner, "-");
    n->hasDialogue = 0;
    n->homeX = x;
    n->homeY = y;
    n->nextMoveAt = 0;
    n->dead = 0;
    n->respawnAt = 0;
    n->fightingPlayer = -1;
    n->nextAttackAt = n->lastCombatAt = 0;
}
void deleteNPC(Npc* n) {
    deleteEntity(n->entity);
    free(n->entity);
    free(n->curHealth);
    free(n->maxHealth);
    free(n->npcID);
    free(n->serverID);
    free(n->powerLevel);
    for (int i = 0; i < NUM_NPC_CLICK_OPTIONS; i++)
        free(n->options[i]);
    free(n);
}

/* initNPCFromFile(n,id):
    initializes an NPC using its type from the NPC library
    (data/npc/npcdata.txt, loaded once at startup by npcLib_init)
*/
int initNPCFromFile(Npc* n, int id) {
    NpcDef* d = npcLib_get(id);
    if (d == NULL) {
        printf("[NPC] unknown NPC type %d\n", id);
        return 0;
    }
    initNPC(n, id, 0, 0, 0, d->hp, d->name);
    for (int i = 0; i < NUM_NPC_CLICK_OPTIONS; i++) {
        if (d->options[i])
            addNPCClickOption(n, i);
    }
    setNPCPowerLevel(n, d->level);
    return 1;
}

/* after its type was edited: new name, level, hitpoints and options */
void refreshNPCFromType(Npc* n) {
    NpcDef* d = npcLib_get(*(n->npcID));
    if (d == NULL)
        return;
    setEntityName(n->entity, d->name);
    *(n->maxHealth) = d->hp;
    if (*(n->curHealth) > d->hp)
        *(n->curHealth) = d->hp;
    for (int i = 0; i < NUM_NPC_CLICK_OPTIONS; i++)
        *(n->options[i]) = d->options[i] ? 1 : 0;
    setNPCPowerLevel(n, d->level);
}

/* setNPCCoords(n,x,y,z);
    @param n: the NPC to move
    @param x,y,z: coordinates to move the NPC to
    this moves the npc's associated entity
*/
void setNPCCoords(Npc* n, int x, int y, int z) {
    setEntityCoordinates(n->entity,x,y,z);
}


char* npcName(Npc* n) {
    return n->entity->name;
}

int npcX(Npc* n) {
    return *(n->entity->absX);
}
int npcY(Npc* n) {
    return *(n->entity->absY);
}
int npcZ(Npc* n) {
    return *(n->entity->absZ);
}

void printNPC(Npc* n) {
    printf("[NPC] id=%d, level=%d, hp=%d, coords=%d,%d,%d, name=<%s> (server id = %d)\n",*(n->npcID),*(n->powerLevel),*(n->maxHealth),npcX(n),npcY(n),npcZ(n),npcName(n),*(n->serverID));
}

void addNPCClickOption(Npc* n, int op) {
    if (op>=NUM_NPC_CLICK_OPTIONS)
        return;
    printf("[NPC] adding click option %d to %s\n",op,npcName(n));
    *(n->options[op])=1;
}
void removeNPCClickOption(Npc* n, int op) {
    if (op>=NUM_NPC_CLICK_OPTIONS)
        return;
    *(n->options[op])=0;
}

void setNPCPowerLevel(Npc* n, int to) {
    printf("[NPC] set %s power level to %d\n",npcName(n),to);
    *(n->powerLevel)=to;
}
