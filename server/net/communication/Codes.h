#ifndef H_CODES
#define H_CODES

#define CLIENT_SIGNATURE "808080"

//tokens
#define SPLIT ";+;"
#define HALT ";!;"
#define PADDED_HALT " ;!; "

//misc
#define BAD_PACKET "badpacket"
#define UPDATE_CLIENT "youneedtoupdate"

//actions - to client
#define SEND_PLAYER_ID "heresyourid"
#define SEND_PLAYER_DATA "heresdata"
#define SEND_PLAYER_COORDS "herescoords"
#define INVALID_LOGIN "invalidlogin"
#define LOGOUT_PLAYER "bye"
#define KICK_PLAYER "gtfo"
#define SHOW_PLAYER "hereis"
#define HIDE_PLAYER "hereisnt"
#define SEND_PLAYER_MAP "511"
#define SEND_INFOBOX_MSG "513"
#define PUBLIC_CHAT_FROM "515"
#define SHOW_NPC "516"

//actions - from client
#define LOGIN_REQUEST "logmein"
#define PLAYER_INFO_REQUEST "getmyinfo"
#define PLAYER_MOVEMENT_REQUEST "moveme"
#define PLAYER_LOGOUT_REQUEST "logmeout"
#define PLAYER_LOGIN_MAP_REQUEST "510"
#define SEND_MAP_EDIT "512"
#define SEND_PUBLIC_CHAT "514"

//builder actions - from client (each is followed by its arguments)
#define SAVE_CHUNK "541"          // section, 504 chars of tile codes
#define CREATE_TILE "542"         // walk,slow,dps,swim, name, art
#define EDIT_TILE "559"           // id, walk,slow,dps,swim, name, art or "-" (admins, or the tile's maker)
#define EDIT_NPC "540"            // id, level, hp, options, name, art or "-", wander,cross,maxhit,def,respawn (admins, or the NPC's maker)
#define GET_TILE_ART "543"        // tile id (up to 9 ids)
#define CREATE_NPC "544"          // level, hp, options("10"=talk,attack), name, art, wander,cross,maxhit,def,respawn
#define GET_NPC_ART "545"         // npc type id (up to 9 ids)
#define SPAWN_NPC "546"           // type, x, y, dialogue or "-"
#define REMOVE_NPC "547"          // spawn key
#define TALK_TO_NPC "548"         // spawn key
#define GET_WORLD_MAP "549"
#define TRAVEL_TO "550"           // section
#define SET_DIALOGUE "551"        // spawn key, dialogue or "-"
#define GET_CATALOG "552"

//builder actions - to client
#define NPC_HERE "530"            // key,type,x,y,lvl,ops,hasDialogue,canManage,placedBy,name
#define NPC_GONE "531"            // key
#define NPC_DIALOGUE "532"        // key, dialogue
#define TILE_CATALOG "560"        // id,walk,custom,slow,dps,swim,creator,name|...
#define TILE_ART "561"            // id, art
#define CHUNK_STATUS "562"        // section, canEdit, reason, isAdmin, builtBy
#define BUILD_RESULT "563"        // ok(0/1), kind, id, message
#define NPC_CATALOG "564"         // id,lvl,hp,ops,hasArt,wander,cross,maxhit,def,respawn,creator,name|...
#define NPC_ART "565"             // id, art
#define WORLD_MAP "566"           // B,count | C,entries | E

//player actions - from client
#define SET_LOOK "553"            // appearance code
#define GET_MINIMAP "554"
#define CHECK_PLAYER "555"        // name
#define SEND_PM "556"             // to, text
#define OPEN_CONVO "557"          // other player
#define CHANGE_PASSWORD "558"     // old, new

//player info - to client
#define PLAYER_HERE "533"         // id, x, y, name, look, hp, maxhp, weapon,head
#define PLAYER_HIT "575"          // id, damage (0 = just a health change), hp, maxhp
#define YOU_DIED "576"
#define EQUIPMENT "577"           // slot,item|... or "-"
#define GROUND_ITEM "578"         // id, item, amount, x, y
#define GROUND_GONE "579"         // id
#define COMBAT_ANIM "590"         // p (player attacks npc) or n (npc attacks player), attacker id, target id
#define NPC_HIT "591"             // npc key, damage, hp, maxhp
#define XP_INFO "593"             // xp, xp at this level, xp for the next, level, skill points
#define QUEST_STATE "594"         // quest id, state
// client -> server: items, combat
#define EQUIP_ITEM "580"          // inventory slot
#define UNEQUIP_ITEM "581"        // equipment slot
#define ATTACK_NPC "582"          // npc key
#define PICK_UP "583"             // ground item id
#define CHOOSE_SKILL "584"        // power / health
#define DIALOGUE_ACTION "585"     // npc key, action number (scripted dialogue, e.g. the tutorial)
#define PLAYER_GONE "534"         // id
#define MY_LOOK "537"             // look, chosen(0/1)
#define MINIMAP "567"             // center section, sec,data|...
#define INVENTORY "568"           // slot,item,amount|...
#define MY_STATS "569"            // level, hp, maxhp, power, maxpower, cardio, maxcardio
#define PLAYER_EXISTS "570"       // name, 0/1
#define PM_LIST "571"             // other,unread|...
#define PM_HISTORY "572"          // other, time~from~text|...
#define PM_NEW "573"              // from, to, time, text
#define ACCOUNT_INFO "574"        // name, created

//actions - unsorted
#define SUCCESS_LOGIN "successlogin"
#define NEWPROFILE_LOGIN "createnewprofile"
#define PLAYER_MOVEMENT_REQUEST "moveme"

#endif
