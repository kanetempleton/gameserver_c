#include "NpcLib.h"
#include "Items.h"
#include <strings.h>
#include "../../util/text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define NPC_FILE "data/npc/npcdata.txt"
#define NPC_ART_DIR "data/npc/art"
#define DIALOGUE_DIR "data/npc/dialogue"

static NpcDef defs[NPC_MAX_TYPES];
static int numDefs = 0;

static void saveDefs(void) {
    size_t cap = (size_t)numDefs * 96 + 1024;
    char* out = malloc(cap);
    size_t len = 0;
    len += snprintf(out + len, cap - len,
        "# NPC TYPES - one per line: <id> <tokens...>\n"
        "#\n"
        "# hp <num>   = hitpoints\n"
        "# lvl <num>  = power level\n"
        "# op <num>   = enable a click option (0 = talk to, 1 = attack)\n"
        "# walk <num> = wanders within <num> tiles of where it was placed (0 = stays put)\n"
        "# thru <num> = can walk on tiles up to this slowness (0 = normal ground only)\n"
        "# hit <num>  = most damage it does in one hit     def <num> = defence\n"
        "# respawn <seconds> = time to come back after being killed (default 60)\n"
        "# drop <item id> = what it leaves behind when killed\n"
        "# by <name>  = player who made it (player-made NPCs have art/<id>.txt)\n"
        "# n <text>   = name (always last)\n"
        "#\n"
        "# START OF DATA\n");
    for (int i = 0; i < numDefs; i++) {
        NpcDef* d = &defs[i];
        len += snprintf(out + len, cap - len, "%d lvl %d hp %d", d->id, d->level, d->hp);
        for (int o = 0; o < 2; o++) {
            if (d->options[o])
                len += snprintf(out + len, cap - len, " op %d", o);
        }
        if (d->wander)
            len += snprintf(out + len, cap - len, " walk %d", d->wander);
        if (d->cross)
            len += snprintf(out + len, cap - len, " thru %d", d->cross);
        if (d->maxHit)
            len += snprintf(out + len, cap - len, " hit %d", d->maxHit);
        if (d->def)
            len += snprintf(out + len, cap - len, " def %d", d->def);
        if (d->respawn != NPC_DEFAULT_RESPAWN)
            len += snprintf(out + len, cap - len, " respawn %d", d->respawn);
        len += snprintf(out + len, cap - len, " drop %d", d->drop);
        if (d->creator[0] && strcmp(d->creator, "-") != 0)
            len += snprintf(out + len, cap - len, " by %s", d->creator);
        len += snprintf(out + len, cap - len, " n %s\n", d->name);
    }
    len += snprintf(out + len, cap - len, "EOF\n");
    writeFileAtomic(NPC_FILE, out);
    free(out);
}

void npcLib_init(void) {
    makeDirs(NPC_ART_DIR);
    makeDirs(DIALOGUE_DIR);
    numDefs = 0;
    int upgraded = 0;
    FILE* fp = fopen(NPC_FILE, "r");
    if (fp == NULL) {
        printf("[npc] %s not found\n", NPC_FILE);
        return;
    }
    char line[512];
    while (fgets(line, sizeof(line), fp) && numDefs < NPC_MAX_TYPES) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] < '0' || line[0] > '9')
            continue;                         /* comments, EOF */
        NpcDef d;
        memset(&d, 0, sizeof(d));
        strcpy(d.creator, "-");
        d.level = 1;
        d.respawn = NPC_DEFAULT_RESPAWN;
        int hasDrop = 0;
        char* save = NULL;
        char* tok = strtok_r(line, " ", &save);
        d.id = (int)strtol(tok, NULL, 10);
        int named = 0;
        while ((tok = strtok_r(NULL, " ", &save)) != NULL) {
            if (strcmp(tok, "n") == 0) {
                char* rest = save ? save : "";
                while (*rest == ' ')
                    rest++;
                snprintf(d.name, sizeof(d.name), "%s", rest);
                size_t l = strlen(d.name);
                while (l > 0 && d.name[l - 1] == ' ')
                    d.name[--l] = '\0';
                named = 1;
                break;
            }
            char* val = strtok_r(NULL, " ", &save);
            if (val == NULL)
                break;
            if (strcmp(tok, "hp") == 0) d.hp = atoi(val);
            else if (strcmp(tok, "lvl") == 0) d.level = atoi(val);
            else if (strcmp(tok, "walk") == 0) d.wander = atoi(val);
            else if (strcmp(tok, "thru") == 0) d.cross = atoi(val);
            else if (strcmp(tok, "hit") == 0) d.maxHit = atoi(val);
            else if (strcmp(tok, "def") == 0) d.def = atoi(val);
            else if (strcmp(tok, "respawn") == 0) d.respawn = atoi(val);
            else if (strcmp(tok, "drop") == 0) { d.drop = atoi(val); hasDrop = 1; }
            else if (strcmp(tok, "op") == 0) {
                int o = atoi(val);
                if (o >= 0 && o < 2) d.options[o] = 1;
            }
            else if (strcmp(tok, "by") == 0) snprintf(d.creator, sizeof(d.creator), "%s", val);
            /* anything else (e.g. mhit) is ignored */
        }
        if (!named || npcLib_get(d.id) != NULL)
            continue;
        if (!hasDrop) {                      /* written before NPCs could drop things */
            upgraded = 1;
            if (strcasecmp(d.name, "Raccoon") == 0)
                d.drop = ITEM_RACCOON_TAIL;  /* the tutorial's raccoon leaves its tail */
        }
        char path[128];
        snprintf(path, sizeof(path), NPC_ART_DIR "/%d.txt", d.id);
        d.hasArt = access(path, R_OK) == 0;
        defs[numDefs++] = d;
    }
    fclose(fp);
    if (upgraded)
        saveDefs();                          /* write the new fields out once */
    printf("[npc] %d NPC types in the library\n", numDefs);
}

int npcLib_count(void) { return numDefs; }
NpcDef* npcLib_at(int i) { return (i >= 0 && i < numDefs) ? &defs[i] : NULL; }

NpcDef* npcLib_get(int id) {
    for (int i = 0; i < numDefs; i++) {
        if (defs[i].id == id)
            return &defs[i];
    }
    return NULL;
}

/* level 0 = no level shown over its head */
static int checkStats(int level, int hp, char* err, int errLen) {
    if (level < 0 || level > NPC_MAX_LEVEL || hp < 1 || hp > NPC_MAX_HP) {
        snprintf(err, errLen, "Level must be 0-%d and hitpoints 1-%d.", NPC_MAX_LEVEL, NPC_MAX_HP);
        return 0;
    }
    return 1;
}

int npcLib_update(int id, const char* name, int level, int hp, int talk, int attack,
                  const char* art, char* err, int errLen) {
    NpcDef* d = npcLib_get(id);
    if (d == NULL) {
        snprintf(err, errLen, "That NPC doesn't exist any more.");
        return -1;
    }
    if (!validDisplayName(name, NPC_NAME_MAX)) {
        snprintf(err, errLen, "NPC names are 1-%d letters, numbers or spaces.", NPC_NAME_MAX);
        return -1;
    }
    if (!checkStats(level, hp, err, errLen))
        return -1;
    for (int i = 0; i < numDefs; i++) {
        if (defs[i].id != id && strcasecmp(defs[i].name, name) == 0) {
            snprintf(err, errLen, "There's already an NPC called '%s'.", defs[i].name);
            return -1;
        }
    }
    if (art != NULL) {
        if (!validArt(art) || artIsBlank(art)) {
            snprintf(err, errLen, "Draw your NPC first - the canvas is empty.");
            return -1;
        }
        char path[128];
        snprintf(path, sizeof(path), NPC_ART_DIR "/%d.txt", id);
        if (writeFileAtomic(path, art) != 0) {
            snprintf(err, errLen, "The server couldn't save the NPC.");
            return -1;
        }
        d->hasArt = 1;
    }
    d->level = level;
    d->hp = hp;
    d->options[NPC_OPTION_TALK] = talk ? 1 : 0;
    d->options[NPC_OPTION_ATTACK] = attack ? 1 : 0;
    snprintf(d->name, sizeof(d->name), "%s", name);
    saveDefs();
    return 0;
}

void npcLib_setMovement(int id, int wander, int cross) {
    NpcDef* d = npcLib_get(id);
    if (d == NULL)
        return;
    d->wander = wander < 0 ? 0 : wander > NPC_MAX_WANDER ? NPC_MAX_WANDER : wander;
    d->cross = cross < 0 ? 0 : cross > NPC_MAX_CROSS ? NPC_MAX_CROSS : cross;
    saveDefs();
}

void npcLib_setCombat(int id, int maxHit, int def, int respawn) {
    NpcDef* d = npcLib_get(id);
    if (d == NULL)
        return;
    d->maxHit = maxHit < 0 ? 0 : maxHit > NPC_MAX_HIT ? NPC_MAX_HIT : maxHit;
    d->def = def < 0 ? 0 : def > NPC_MAX_DEF ? NPC_MAX_DEF : def;
    d->respawn = respawn < 1 ? 1 : respawn > NPC_MAX_RESPAWN ? NPC_MAX_RESPAWN : respawn;
    saveDefs();
}

int npcLib_create(const char* name, int level, int hp, int talk, int attack,
                  const char* art, const char* creator, char* err, int errLen) {
    if (!validDisplayName(name, NPC_NAME_MAX)) {
        snprintf(err, errLen, "NPC names are 1-%d letters, numbers or spaces.", NPC_NAME_MAX);
        return -1;
    }
    if (!checkStats(level, hp, err, errLen))
        return -1;
    if (!validArt(art) || artIsBlank(art)) {
        snprintf(err, errLen, "Draw your NPC first - the canvas is empty.");
        return -1;
    }
    if (numDefs >= NPC_MAX_TYPES) {
        snprintf(err, errLen, "The NPC library is full.");
        return -1;
    }
    for (int i = 0; i < numDefs; i++) {
        if (strcasecmp(defs[i].name, name) == 0) {
            snprintf(err, errLen, "There's already an NPC called '%s'.", defs[i].name);
            return -1;
        }
    }
    int id = NPC_FIRST_CUSTOM;
    for (int i = 0; i < numDefs; i++) {
        if (defs[i].id >= id)
            id = defs[i].id + 1;
    }
    char path[128];
    snprintf(path, sizeof(path), NPC_ART_DIR "/%d.txt", id);
    if (writeFileAtomic(path, art) != 0) {
        snprintf(err, errLen, "The server couldn't save the NPC.");
        return -1;
    }
    NpcDef* d = &defs[numDefs++];
    memset(d, 0, sizeof(*d));
    d->id = id;
    d->level = level;
    d->hp = hp;
    d->options[NPC_OPTION_TALK] = talk ? 1 : 0;
    d->options[NPC_OPTION_ATTACK] = attack ? 1 : 0;
    d->hasArt = 1;
    d->respawn = NPC_DEFAULT_RESPAWN;
    snprintf(d->name, sizeof(d->name), "%s", name);
    snprintf(d->creator, sizeof(d->creator), "%s", creator);
    saveDefs();
    return id;
}

int npcLib_loadArt(int id, char* out) {
    NpcDef* d = npcLib_get(id);
    if (d == NULL || !d->hasArt)
        return -1;
    char path[128];
    snprintf(path, sizeof(path), NPC_ART_DIR "/%d.txt", id);
    char buf[ART_LEN + 8];
    if (readFileInto(path, buf, sizeof(buf)) < ART_LEN)
        return -1;
    buf[ART_LEN] = '\0';
    if (!validArt(buf))
        return -1;
    memcpy(out, buf, ART_LEN + 1);
    return 0;
}

/* ---------------- dialogue ---------------- */

int dialogue_valid(const char* d, char* err, int errLen) {
    if (strlen(d) > DIALOGUE_MAX_LEN) {
        snprintf(err, errLen, "That dialogue is too long.");
        return 0;
    }
    char copy[DIALOGUE_MAX_LEN + 1];
    snprintf(copy, sizeof(copy), "%s", d);
    char* pages[DIALOGUE_MAX_PAGES + 1];
    int np = splitExact(copy, "|", pages, DIALOGUE_MAX_PAGES + 1);
    if (np < 1 || np > DIALOGUE_MAX_PAGES) {
        snprintf(err, errLen, "Dialogue needs 1-%d pages.", DIALOGUE_MAX_PAGES);
        return 0;
    }
    for (int p = 0; p < np; p++) {
        char* parts[DIALOGUE_MAX_REPLIES + 2];
        int n = splitExact(pages[p], "^", parts, DIALOGUE_MAX_REPLIES + 2);
        if (n > DIALOGUE_MAX_REPLIES + 1) {
            snprintf(err, errLen, "Page %d has too many replies.", p + 1);
            return 0;
        }
        if (!validFreeText(parts[0], DIALOGUE_TEXT_MAX)) {
            snprintf(err, errLen, "Page %d: the NPC needs something to say (max %d characters).", p + 1, DIALOGUE_TEXT_MAX);
            return 0;
        }
        for (int r = 1; r < n; r++) {
            char* rt[3];
            if (splitExact(parts[r], "~", rt, 3) != 2 || !validFreeText(rt[0], DIALOGUE_REPLY_MAX)) {
                snprintf(err, errLen, "Page %d: reply %d needs text (max %d characters).", p + 1, r, DIALOGUE_REPLY_MAX);
                return 0;
            }
            if (strcmp(rt[1], "n") == 0)
                continue;
            char* end;
            long t = strtol(rt[1], &end, 10);
            if (*end != '\0' || rt[1][0] == '\0' || t < 0 || t > np) {
                snprintf(err, errLen, "Page %d: reply %d goes to a page that doesn't exist.", p + 1, r);
                return 0;
            }
        }
    }
    return 1;
}

int dialogue_save(int key, const char* d) {
    char path[128];
    snprintf(path, sizeof(path), DIALOGUE_DIR "/%d.txt", key);
    return writeFileAtomic(path, d);
}

int dialogue_load(int key, char* out, int cap) {
    char path[128];
    snprintf(path, sizeof(path), DIALOGUE_DIR "/%d.txt", key);
    if (readFileInto(path, out, cap) <= 0)
        return -1;
    out[strcspn(out, "\r\n")] = '\0';
    char err[128];
    return dialogue_valid(out, err, sizeof(err)) ? 0 : -1;
}

void dialogue_delete(int key) {
    char path[128];
    snprintf(path, sizeof(path), DIALOGUE_DIR "/%d.txt", key);
    unlink(path);
}
