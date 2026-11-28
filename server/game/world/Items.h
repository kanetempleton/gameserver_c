#ifndef H_ITEMS
#define H_ITEMS
/* Item definitions. The client has the same table (gfx/ui/Items.c) for
 * names, pictures and bonuses; ids must match. */

enum { SLOT_HEAD = 0, SLOT_TORSO, SLOT_LEGS, SLOT_FEET, SLOT_HANDS, SLOT_WEAPON, SLOT_SHIELD, EQUIP_SLOTS };

#define ITEM_DOLLAR 1
#define ITEM_SWORD 2
#define ITEM_RACCOON_TAIL 3
#define ITEM_RACCOON_HAT 4

typedef struct {
    int id;
    const char* name;
    int stackable;
    int slot;            /* equipment slot, or -1 */
    int damage, accuracy, def;
} ItemDef;

const ItemDef* item_get(int id);     /* NULL if unknown */
#endif
