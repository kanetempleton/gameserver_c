#include "Items.h"
#include <stddef.h>

static const ItemDef items[] = {
    {ITEM_DOLLAR,       "Dollar Bill",       1, -1,          0, 0, 0},
    {ITEM_SWORD,        "Sword",             0, SLOT_WEAPON, 2, 2, 0},
    {ITEM_RACCOON_TAIL, "Raccoon Tail",      0, -1,          0, 0, 0},
    {ITEM_RACCOON_HAT,  "Raccoon Tail Hat",  0, SLOT_HEAD,   0, 0, 1},
};

const ItemDef* item_get(int id) {
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (items[i].id == id)
            return &items[i];
    }
    return NULL;
}
